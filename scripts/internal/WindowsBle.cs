// The other side of the Bluetooth checks of scripts/radiotest, on the Bluetooth of a Windows PC. radiotest compiles it
// with the C# compiler that comes with Windows (C# 5), so there is nothing to install.
//
//   WindowsBle probe    says whether this PC has Bluetooth: "bluetooth on", or why not
//   WindowsBle client   uses demo/ble_temp_sensor: connects, pairs with the passkey, connects again
//                       once it is told to go on
//   WindowsBle server   is a device for demo/ble_explorer, until a line or the end of the input comes
//
// It prints one "key value" for a line. The client reads the passkey that the board shows from its input; the server
// prints the one that the board is to be told. Both undo their pairing in Windows, also when their input ends early.

using System;
using System.Collections.Concurrent;
using System.Threading;
using Windows.Devices.Bluetooth;
using Windows.Devices.Bluetooth.Advertisement;
using Windows.Devices.Bluetooth.GenericAttributeProfile;
using Windows.Devices.Enumeration;
using Windows.Foundation;
using Windows.Storage.Streams;

public static class Program {
  const string kBoardName = "consulate";

  static volatile bool g_cancelled;    // the input has ended: nobody waits for the result any more
  static volatile bool g_cleaning_up;  // and yet this has to finish

  static T Wait<T>(IAsyncOperation<T> operation) {
    var end = DateTime.Now.AddSeconds(40);
    while (operation.Status == AsyncStatus.Started) {
      if (g_cancelled && !g_cleaning_up) throw new Exception("stopped");
      if (DateTime.Now > end) throw new Exception("Windows did not finish in 40 s");
      Thread.Sleep(10);
    }
    return operation.GetResults();
  }
  static void Say(string key, object value) {
    lock (typeof(Program)) {
      Console.WriteLine("{0} {1}", key, value);
      Console.Out.Flush();
    }
  }
  static Guid Uuid(int uuid) { return new Guid(string.Format("{0:x8}-0000-1000-8000-00805f9b34fb", uuid)); }
  static IBuffer Bytes(params byte[] bytes) {
    var writer = new DataWriter();
    writer.WriteBytes(bytes);
    return writer.DetachBuffer();
  }
  static string Hex(IBuffer buffer) {
    var bytes = new byte[buffer.Length];
    DataReader.FromBuffer(buffer).ReadBytes(bytes);
    return BitConverter.ToString(bytes);
  }

  public static int Main(string[] arguments) {
    var result = 1;
    try {
      if (arguments.Length == 1 && arguments[0] == "probe") result = Probe();
      if (arguments.Length == 1 && arguments[0] == "client") result = Client();
      if (arguments.Length == 1 && arguments[0] == "server") result = Server();
    } catch (Exception e) {
      Say("error", e.Message.Replace("\r", "").Replace("\n", " "));
    }
    Environment.Exit(result);  // not held up by a thread that still waits for something
    return result;
  }

  static int Probe() {
    var adapter = Wait(BluetoothAdapter.GetDefaultAsync());
    if (adapter == null) {
      Say("bluetooth", "missing");
    } else if (!adapter.IsLowEnergySupported || !adapter.IsCentralRoleSupported || !adapter.IsPeripheralRoleSupported) {
      Say("bluetooth", "without Low Energy, or not for both roles");
    } else {
      Say("bluetooth", Wait(adapter.GetRadioAsync()).State.ToString().ToLowerInvariant());
    }
    return 0;
  }

  // --- client ---

  static readonly BlockingCollection<string> g_passkeys = new BlockingCollection<string>();

  static void ReadPasskeys() {
    for (var line = Console.ReadLine(); line != null; line = Console.ReadLine()) g_passkeys.Add(line.Trim());
    g_cancelled = true;
    g_passkeys.CompleteAdding();
  }

  static ulong FindBoard() {
    var address = 0ul;
    var seen = new ManualResetEvent(false);
    var watcher = new BluetoothLEAdvertisementWatcher();
    watcher.ScanningMode = BluetoothLEScanningMode.Active;
    watcher.AdvertisementFilter.Advertisement.LocalName = kBoardName;
    watcher.Received += (s, a) => { address = a.BluetoothAddress; seen.Set(); };
    watcher.Start();
    var found = seen.WaitOne(20000);
    watcher.Stop();
    if (!found) throw new Exception("no device called " + kBoardName + " advertises");
    return address;
  }

  static void Unpair(ulong address) {
    using (var device = Wait(BluetoothLEDevice.FromBluetoothAddressAsync(address))) {
      if (device != null && device.DeviceInformation.Pairing.IsPaired) {
        Say("unpaired", Wait(device.DeviceInformation.Pairing.UnpairAsync()).Status);
      }
    }
  }

  static int Client() {
    new Thread(ReadPasskeys).Start();
    var address = FindBoard();
    Unpair(address);  // of an earlier run
    try {
      UseBoard(address, "first", true);
      Thread.Sleep(5000);  // for Windows to let go of the connection
      Say("ready-for-again", "yes");
      string line;  // the board may get a reset now
      if (!g_passkeys.TryTake(out line, 60000)) throw new Exception("nobody said to go on");
      UseBoard(address, "again", false);
    } finally {
      g_cleaning_up = true;
      Unpair(address);
    }
    return 0;
  }

  static void UseBoard(ulong address, string round, bool pair) {
    using (var device = Wait(BluetoothLEDevice.FromBluetoothAddressAsync(address))) {
      var services = Wait(device.GetGattServicesAsync(BluetoothCacheMode.Uncached));
      Say(round + ".services", services.Status);
      GattCharacteristic temperature = null, light = null;
      foreach (var service in services.Services) {
        if (service.Uuid != Uuid(0x181a) && service.Uuid != Uuid(0x1815)) continue;
        foreach (var c in Wait(service.GetCharacteristicsAsync(BluetoothCacheMode.Uncached)).Characteristics) {
          if (c.Uuid == Uuid(0x2a6e)) temperature = c;
          if (c.Uuid == Uuid(0x2a56)) light = c;
        }
      }
      if (temperature == null || light == null) throw new Exception("the board's characteristics are missing");
      Say(round + ".temperature", Wait(temperature.ReadValueAsync(BluetoothCacheMode.Uncached)).Status);
      if (pair) {
        Say(round + ".led-before-pairing", Wait(light.ReadValueAsync(BluetoothCacheMode.Uncached)).Status);
        var custom = device.DeviceInformation.Pairing.Custom;
        custom.PairingRequested += (s, a) => {
          string passkey;
          if (g_passkeys.TryTake(out passkey, 30000)) a.Accept(passkey);
        };
        Say(round + ".pairing", Wait(custom.PairAsync(DevicePairingKinds.ProvidePin,
                                                      DevicePairingProtectionLevel.EncryptionAndAuthentication)).Status);
      }
      foreach (var value in new byte[] { 1, 0 }) {
        Say(round + ".led-write-" + value, Wait(light.WriteValueWithResultAsync(Bytes(value))).Status);
        var read = Wait(light.ReadValueAsync(BluetoothCacheMode.Uncached));
        Say(round + ".led-read-" + value, read.Status == GattCommunicationStatus.Success ? Hex(read.Value) : "" + read.Status);
      }
      var count = 0;
      temperature.ValueChanged += (s, a) => { Interlocked.Increment(ref count); };
      Say(round + ".subscribe", Wait(temperature.WriteClientCharacteristicConfigurationDescriptorAsync(
          GattClientCharacteristicConfigurationDescriptorValue.Notify)));
      Thread.Sleep(5000);
      Say(round + ".notifications", count);
      foreach (var service in services.Services) service.Dispose();
    }
    GC.Collect();  // what still refers to the device keeps the connection up
    GC.WaitForPendingFinalizers();
  }

  // --- server: service c0d0, with c0d1 to read and subscribe to, c0d2 to write, and c0d3 to read once paired ---

  static BluetoothLEDevice g_peer;
  static readonly object g_peer_lock = new object();

  static GattLocalCharacteristic Add(GattLocalService service, int uuid, GattCharacteristicProperties properties,
                                     GattProtectionLevel level) {
    var parameters = new GattLocalCharacteristicParameters();
    parameters.CharacteristicProperties = properties;
    parameters.ReadProtectionLevel = level;
    parameters.WriteProtectionLevel = level;
    return Wait(service.CreateCharacteristicAsync(Uuid(uuid), parameters)).Characteristic;
  }

  static void Answer(GattLocalCharacteristic characteristic, string key, byte[] value, Action<string> peer) {
    characteristic.ReadRequested += (s, a) => {
      var deferral = a.GetDeferral();
      var id = a.Session.DeviceId.Id;
      Wait(a.GetRequestAsync()).RespondWithValue(Bytes(value));
      Say("read", key);
      deferral.Complete();
      if (peer != null) new Thread(() => peer(id)).Start();
    };
  }

  // Windows gives the passkey only to a program that asked for the pairing, and otherwise shows it in a window of its
  // own. So this asks too. The board takes no notice of that: the pairing starts with its own request.
  static void ExpectPairing(string id) {
    lock (g_peer_lock) {
      if (g_peer != null) return;
      g_peer = Wait(BluetoothLEDevice.FromIdAsync(id));
    }
    try {
      var custom = g_peer.DeviceInformation.Pairing.Custom;
      custom.PairingRequested += (s, a) => {
        Say("passkey", a.Pin);
        a.Accept();
      };
      Say("ready-to-pair", "yes");
      Say("pairing", Wait(custom.PairAsync(DevicePairingKinds.DisplayPin,
                                           DevicePairingProtectionLevel.EncryptionAndAuthentication)).Status);
    } catch (Exception e) {
      Say("pairing", e.Message);
    }
  }

  static int Server() {
    var created = Wait(GattServiceProvider.CreateAsync(Uuid(0xc0d0)));
    if (created.Error != BluetoothError.Success) throw new Exception("Windows cannot be a Bluetooth device: " + created.Error);
    var provider = created.ServiceProvider;
    var open = GattProtectionLevel.Plain;
    var value = Add(provider.Service, 0xc0d1, GattCharacteristicProperties.Read | GattCharacteristicProperties.Notify, open);
    var input = Add(provider.Service, 0xc0d2, GattCharacteristicProperties.Write, open);
    var secret = Add(provider.Service, 0xc0d3, GattCharacteristicProperties.Read,
                     GattProtectionLevel.EncryptionAndAuthenticationRequired);
    Answer(value, "c0d1", new byte[] { 0x12, 0x34 }, ExpectPairing);
    Answer(secret, "c0d3", new byte[] { 0x33 }, null);
    input.WriteRequested += (s, a) => {
      var deferral = a.GetDeferral();
      var request = Wait(a.GetRequestAsync());
      Say("written", Hex(request.Value));
      if (request.Option == GattWriteOption.WriteWithResponse) request.Respond();
      deferral.Complete();
    };
    var parameters = new GattServiceProviderAdvertisingParameters();
    parameters.IsConnectable = true;
    parameters.IsDiscoverable = true;
    try {
      provider.StartAdvertising(parameters);
      Say("advertising", "yes");
      var stop = new ManualResetEvent(false);
      new Thread(() => { Console.ReadLine(); stop.Set(); }).Start();
      for (var i = 0; i < 180 && !stop.WaitOne(1000); ++i) {
        if (value.SubscribedClients.Count > 0) Wait(value.NotifyValueAsync(Bytes((byte)i)));
      }
    } finally {
      provider.StopAdvertising();
      if (g_peer != null) {
        var pairing = Wait(DeviceInformation.CreateFromIdAsync(g_peer.DeviceId)).Pairing;
        if (pairing.IsPaired) Say("unpaired", Wait(pairing.UnpairAsync()).Status);
      }
    }
    return 0;
  }
}

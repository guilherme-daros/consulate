#include <bitset>
#include <cstdint>
#include <iomanip>
#include <iostream>

#include "mmio/Access.hpp"
#include "mmio/AtomicOps.hpp"
#include "mmio/Field.hpp"
#include "mmio/Register.hpp"

namespace {

enum class Mode : std::uint32_t {
  Idle = 0,
  Normal = 1,
  Fast = 2,
  Burst = 3,
};

struct CtrlReg : mmio::Register<CtrlReg, mmio::access::RW, mmio::SimulatedRp2040AtomicOps> {
  using Enable = mmio::FlagField<CtrlReg, 0>;
  using IrqEn = mmio::FlagField<CtrlReg, 1>;
  using OpMode = mmio::EnumField<CtrlReg, 2, 2, Mode>;
  using Prescaler = mmio::Field<CtrlReg, 4, 4>;
};

struct StatusReg : mmio::Register<StatusReg, mmio::access::RO, mmio::SimulatedRp2040AtomicOps> {
  using Ready = mmio::FlagField<StatusReg, 0>;
  using Busy = mmio::FlagField<StatusReg, 1>;
};

}  // namespace

int main() {
  CtrlReg ctrl{};
  StatusReg status{};
  mmio::simulate_hw_state(status, 0x01u);  // Ready=1, Busy=0

  ctrl.write(CtrlReg::OpMode::value(Mode::Fast), CtrlReg::Prescaler::value(9));
  ctrl.set<CtrlReg::Enable, CtrlReg::IrqEn>();
  ctrl.toggle<CtrlReg::IrqEn>();

  std::cout << "CTRL   : 0x" << std::hex << std::setw(8) << std::setfill('0') << ctrl.read() << " ("
            << std::bitset<8>(ctrl.read()) << ")\n"
            << std::dec;
  std::cout << "Enable : " << (ctrl.read<CtrlReg::Enable>() ? "yes" : "no") << "\n";
  std::cout << "Mode   : " << static_cast<std::uint32_t>(ctrl.read<CtrlReg::OpMode>()) << "\n";
  std::cout << "Presc  : " << ctrl.read<CtrlReg::Prescaler>() << "\n";
  std::cout << "Ready  : " << (status.read<StatusReg::Ready>() ? "yes" : "no") << "\n";

  return 0;
}

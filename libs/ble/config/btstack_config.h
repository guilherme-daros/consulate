#ifndef CONSULATE_BTSTACK_CONFIG_H
#define CONSULATE_BTSTACK_CONFIG_H

// BTstack as Peripheral.cpp and Central.cpp use it: LE only, one connection, no heap, no logging. Stack.cpp keeps
// the bonds, not BTstack's own store.

#define ENABLE_BLE
#define ENABLE_LE_PERIPHERAL
#define ENABLE_LE_CENTRAL
#define ENABLE_EXPLICIT_PAIRING_ON_SECURITY_REQUEST  // the program starts pairing, not the other side
#define HAVE_EMBEDDED_TIME_MS

// LE Secure Connections, with its elliptic curve in software (BTstack's copy of micro-ecc).
#define ENABLE_LE_SECURE_CONNECTIONS
#define ENABLE_MICRO_ECC_FOR_LE_SECURE_CONNECTIONS

// An LE data packet, L2CAP header included. With its 4 bytes of ACL header it must fit
// Controller::max_send_length (stack::init() checks).
#define HCI_ACL_PAYLOAD_SIZE 251
#define HCI_ACL_CHUNK_SIZE_ALIGNMENT 4

// The controller may send only as much as the host has room for: one that shares its bus with the host's reads would
// otherwise be in its own way.
#define ENABLE_HCI_CONTROLLER_TO_HOST_FLOW_CONTROL
#define HCI_HOST_ACL_PACKET_LEN HCI_ACL_PAYLOAD_SIZE
#define HCI_HOST_ACL_PACKET_NUM 3
#define HCI_HOST_SCO_PACKET_LEN 0
#define HCI_HOST_SCO_PACKET_NUM 0
#define MAX_NR_CONTROLLER_ACL_BUFFERS 3

#define MAX_NR_HCI_CONNECTIONS 1
#define MAX_NR_GATT_CLIENTS 1
#define MAX_NR_SM_LOOKUP_ENTRIES 3
#define MAX_NR_WHITELIST_ENTRIES 1
#define MAX_NR_LE_DEVICE_DB_ENTRIES 5  // four bonds, and a place for the next
#define MAX_ATT_DB_SIZE 512

#endif

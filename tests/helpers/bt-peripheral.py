#!/usr/bin/env python3
"""
BLE peripheral peer for the qorejs GATT tests (tests/test-bluetooth.js with
QOREJS_BT_ADDR) and examples/bluetooth-gatt.js — the scripted stand-in for a
real device. Its central must be ANOTHER adapter (a second host, a phone
running nRF Connect): BlueZ will not connect an adapter to itself.

Uses PyQt6's Qt Bluetooth bindings (python3-pyqt6.qtbluetooth) in the
PERIPHERAL role: one service with one characteristic that is readable,
writable and notifiable, plus a timer that bumps the value every second
(notifying subscribers) — so a read shows the counter, not your last write.

Runs on Qt's BlueZ D-Bus peripheral backend (the 6.8 default): no root and
no bluetoothd -E needed on BlueZ 5.82. That backend never emits connected
and does not surface CCCD writes (BlueZ handles StartNotify), so "connected"
and "cccd" lines may not appear; "disconnected" does.

Prints "adv <adapter-address>" once advertising, then "connected <addr>",
"disconnected", "written <hex>" (central wrote the characteristic) and
"cccd <hex>" (central toggled notifications) as they happen. Runs until
SIGINT or [seconds] (default 300):  bt-peripheral.py [seconds]
"""

import signal
import sys

from PyQt6.QtBluetooth import (
    QBluetoothAddress,
    QBluetoothUuid,
    QLowEnergyCharacteristic,
    QLowEnergyCharacteristicData,
    QLowEnergyController,
    QLowEnergyDescriptorData,
    QLowEnergyServiceData,
)
from PyQt6.QtCore import QTimer, QCoreApplication

SERVICE_UUID = QBluetoothUuid("8e400001-f315-4f60-9fb8-838830daea50")
CHAR_UUID   = QBluetoothUuid("8e400002-f315-4f60-9fb8-838830daea50")

app = QCoreApplication(sys.argv)

char = QLowEnergyCharacteristicData()
char.setUuid(CHAR_UUID)
char.setProperties(QLowEnergyCharacteristic.PropertyType.Read
                   | QLowEnergyCharacteristic.PropertyType.Write
                   | QLowEnergyCharacteristic.PropertyType.Notify)
char.setValue(b"\x00")
cccd = QLowEnergyDescriptorData(
    QBluetoothUuid(QBluetoothUuid.DescriptorType.ClientCharacteristicConfiguration),
    b"\x00\x00")
char.addDescriptor(cccd)

svc_data = QLowEnergyServiceData()
svc_data.setType(QLowEnergyServiceData.ServiceType.ServiceTypePrimary)
svc_data.setUuid(SERVICE_UUID)
svc_data.addCharacteristic(char)

controller = QLowEnergyController.createPeripheral()
service = controller.addService(svc_data)
if service is None:
    sys.exit("FAIL: addService returned None (BlueZ peripheral role refused)")

tick = {"n": 0}

def on_state(state):
    pass  # central connect/disconnect interest only

service.stateChanged.connect(on_state)

def notify_tick():
    if service:
        tick["n"] += 1
        ch = service.characteristic(CHAR_UUID)
        service.writeCharacteristic(ch, bytes([tick["n"] & 0xFF]))

QTimer(service, interval=1000, timeout=notify_tick).start()

from PyQt6.QtBluetooth import QLowEnergyAdvertisingData

adv = QLowEnergyAdvertisingData()
adv.setDiscoverability(QLowEnergyAdvertisingData.Discoverability.DiscoverabilityGeneral)
adv.setIncludePowerLevel(True)
adv.setLocalName("qorejs-peer")
adv.setServices([SERVICE_UUID])

from PyQt6.QtBluetooth import QLowEnergyAdvertisingParameters

controller.connected.connect(
    lambda: print("connected " + controller.remoteAddress().toString(), flush=True))
controller.disconnected.connect(lambda: print("disconnected", flush=True))
service.characteristicChanged.connect(
    lambda c, v: print("written " + bytes(v).hex(), flush=True))
service.descriptorWritten.connect(
    lambda d, v: print("cccd " + bytes(v).hex(), flush=True))

controller.errorOccurred.connect(
    lambda e: print("adv error:", e, controller.errorString(), file=sys.stderr))

controller.startAdvertising(QLowEnergyAdvertisingParameters(), adv, adv)

print("adv " + controller.localAddress().toString(), flush=True)

signal.signal(signal.SIGINT, lambda *_: app.quit())
# hard stop after argv[1] seconds (default 5 min)
QTimer.singleShot(int(sys.argv[1]) * 1000 if len(sys.argv) > 1 else 300000,
                  app.quit)

sys.exit(app.exec())

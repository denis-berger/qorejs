#!/usr/bin/env python3
"""
BLE peripheral peer for the qorejs GATT tests (tests/test-bluetooth.js with
QOREJS_BT_ADDR) and examples/bluetooth-gatt.js — the scripted stand-in for a
real device on machines that have an adapter but no hardware nearby.

Uses PyQt6's Qt Bluetooth bindings (python3-pyqt6.qtbluetooth) in the
PERIPHERAL role: one service with one characteristic that is readable,
writable and notifiable, plus a timer that pushes a notification every
second once a central subscribes.

BEST-EFFORT: the BlueZ D-Bus peripheral backend may refuse to register the
advertisement without bluetoothd experimental features (-E). If it errors
out, run the live tier against any real peripheral instead.

Prints "adv <adapter-address>" once advertising, then runs until SIGINT.
"""

import signal
import sys

from PyQt6.QtBluetooth import (
    QBluetoothAddress,
    QBluetoothUuid,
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
char.setProperties(QLowEnergyCharacteristicData.PropertyType.Read
                   | QLowEnergyCharacteristicData.PropertyType.Write
                   | QLowEnergyCharacteristicData.PropertyType.Notify)
char.setValue(b"\x00")
cccd = QLowEnergyDescriptorData(
    QBluetoothUuid.DescriptorType.ClientCharacteristicConfiguration, b"\x00\x00")
char.addDescriptor(cccd)

svc_data = QLowEnergyServiceData()
svc_data.setType(QLowEnergyServiceData.ServiceType.PrimaryService)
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

controller.errorOccurred.connect(
    lambda e: print("adv error:", e, controller.errorString(), file=sys.stderr))

controller.startAdvertising(QLowEnergyAdvertisingParameters(), adv, adv)

print("adv " + controller.localAddress().toString(), flush=True)

signal.signal(signal.SIGINT, lambda *_: app.quit())
QTimer.singleShot(300000, app.quit)  # hard stop after 5 min

sys.exit(app.exec())

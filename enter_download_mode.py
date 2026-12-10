#!/usr/bin/env python3
import hid

if __name__ == '__main__':
    dev = None
    for d in hid.enumerate():
        if d['usage_page'] == 0xFF00 and d['usage'] == 0xAA:
            dev = hid.Device(path=d['path'])
    if dev is None:
        print("Can not find device")
        exit(19) # ENODEV

    print(f"device error code: {dev.get_feature_report(0xAA, 2).hex(" ")}")

    try:
        dev.send_feature_report(bytes([0xaa, 0xba]))
    except Exception as e:
        print("Device entered download mode")

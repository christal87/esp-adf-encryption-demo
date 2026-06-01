#!/bin/bash

/home/christal/.espressif/python_env/idf5.1_py3.9_env/bin/python /home/christal/.espressif/esp-idf/v5.1/esp-idf/components/esptool_py/esptool/esptool.py -p /dev/ttyUSB1 -b 460800 --before default_reset --after hard_reset --chip esp32  write_flash --flash_mode dio --flash_size detect --flash_freq keep --flash_size keep 0x1000 build/bootloader/bootloader.bin 0x8000 build/partition_table/partition-table.bin 0x10000 build/record_amr_cb.bin

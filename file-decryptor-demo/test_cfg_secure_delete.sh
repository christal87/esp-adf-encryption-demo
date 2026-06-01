#!/bin/bash

BLKSIZE=512

#look for string and return it's byte offset
#BYTEOFFSET=$(sudo grep -aob -m1 "master_key" /dev/mmcblk0 | cut -f1 -d":")
BYTEOFFSET=$(sudo grep -aob -m1 "master_key" /dev/mmcblk0p1 | cut -f1 -d":")
echo Byte offset at: ${BYTEOFFSET}

#compute block offset and do a hexdump at that position
echo Block offset at: $((BYTEOFFSET / BLKSIZE))
#sudo dd status=none count=1 skip="$((BYTEOFFSET / BLKSIZE))" if=/dev/mmcblk0 | hd
sudo dd status=none count=1 skip="$((BYTEOFFSET / BLKSIZE))" if=/dev/mmcblk0p1 | hd

exit 0

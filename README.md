# esp-adf-encryption-demo

Testing audio recording (in various formats) into encrypted files. This is one of my older projects  and is built on top of the ESP-ADF Audio Element API layer using hardware accelerated MbedTLS and an I2S microphone as the input source.  
- ADF version used: "latest" (commit head: 501921b752d5cdc656434539a2f6611ab1251b72, refs/heads/master)  
- IDF version used: v5.1 (commit head: 5c57dfe9490f85ff5c4e02febc598c1bb5ec7632, refs/heads/release/v5.1)  

#### Used toolchain components and their versions:  
- esp32ulp-elf-2.35_20220830-linux-amd64  
- esp-rom-elfs-20230320  
- ninja-1.10.2-linux64  
- openocd-esp32-linux-amd64-0.12.0-esp32-20240318  
- riscv32-esp-elf-12.2.0_20230208-x86_64-linux-gnu  
- riscv32-esp-elf-gdb-12.1_20231023-x86_64-linux-gnu  
- xtensa-esp32-elf-12.2.0_20230208-x86_64-linux-gnu  
- xtensa-esp32s2-elf-12.2.0_20230208-x86_64-linux-gnu  
- xtensa-esp32s3-elf-12.2.0_20230208-x86_64-linux-gnu  
- xtensa-esp-elf-gdb-12.1_20231023-x86_64-linux-gnu  

#### Tasks stats output after optimizing buffer sizes and task priorities (/wo an encryption task running):  
```
| Task            | Priority | Run Time | Percentage | Stack High Water Mark |
|-----------------|----------|----------|------------|-----------------------|
| main            |        1 |     4996 |          0% |                   7204 |
| Tmr Svc         |        1 |       67 |          0% |                   1272 |
| IDLE1           |        0 |  1020000 |         50% |                   1036 |
| IDLE0           |        0 |   400297 |         19% |                    912 |
| iis             |       12 |    48894 |          2% |                   1492 |
| esp_periph      |        5 |     2126 |          0% |                   2276 |
| esp_timer       |       22 |        0 |          0% |                   3576 |
| file            |       10 |    23445 |          1% |                   1976 |
| opus            |       11 |   534247 |         26% |                  48336 |
| ipc0            |        1 |        0 |          0% |                    488 |
| ipc1            |       24 |        0 |          0% |                    480 |
I (8360) REC_AMR_SDCARD: RB1 filled: 0 bytes, RB2 filled: 2 bytes
I (8380) REC_AMR_SDCARD: Free heap: 4192696 bytes
I (8380) REC_AMR_SDCARD: Func:app_main, Line:756, MEM Total:4192696 Bytes, Inter:304395 Bytes, Dram:263075 Bytes, Dram largest free:110592Bytes  
```  
RB1 fill bytes Max: 0, Min: 0, Avg: 0  
RB2 fill bytes Max: 7292, Min: 0, Avg: 15.582  
  
  
#### Tasks stats output after optimizing buffer sizes and task priorities (/w an encryption task running):  
```
| Task            | Priority | Run Time | Percentage | Stack High Water Mark |
|-----------------|----------|----------|------------|-----------------------|
| main            |        1 |     5539 |          0% |                   7196 |
| IDLE1           |        0 |  1010000 |         49% |                   1028 |
| IDLE0           |        0 |   390237 |         19% |                    920 |
| Tmr Svc         |        1 |       43 |          0% |                   1264 |
| iis             |       12 |    49529 |          2% |                   1488 |
| esp_periph      |        5 |     2156 |          0% |                   2284 |
| enc_steam       |       10 |     5469 |          0% |                   1972 |
| file            |        9 |    23733 |          1% |                   1980 |
| ipc1            |       24 |        0 |          0% |                    480 |
| opus            |       11 |   534195 |         26% |                  48312 |
| esp_timer       |       22 |        0 |          0% |                   3568 |
| ipc0            |        1 |        0 |          0% |                    488 |
I (238406476) REC_AMR_SDCARD: RB1 filled: 0 bytes, RB2 filled: 0 bytes
I (238406476) REC_AMR_SDCARD: Func:app_main, Line:532, MEM Total:4162296 Bytes, Inter:294855 Bytes, Dram:253535 Bytes, Dram largest free:110592Bytes
```  
RB1 fill bytes Max: 0, Min: 0, Avg: 0  
RB2 fill bytes Max: 4128, Min: 0, Avg: 8.31142  

#### Analyzing ringbuffer fill minimums and maximums from output logs:  
`cat debug.log | grep "filled" > debug_filled.log`  
`grep "RB1 filled" 20250116_unencrypted_opus_filled.log | awk -F "RB1 filled: " '{print $2}' | awk -F " bytes" '{print $1}' > rb1_values.csv`  
`grep "RB2 filled" 20250116_unencrypted_opus_filled.log | awk -F "RB2 filled: " '{print $2}' | awk -F " bytes" '{print $1}' > rb2_values.csv`  
  
  
```
awk 'BEGIN {max = -1e9; min = 1e9; sum = 0; count = 0} 
     {
         if ($1 > max) max = $1;
         if ($1 < min) min = $1;
         sum += $1;
         count++;
     } 
     END { 
         print "Max:", max; 
         print "Min:", min; 
         if (count > 0) print "Avg:", sum / count; 
         else print "Avg: Undefined (No values)"
     }' rbx_values.csv

```  

# file-decryptor-demo

Device configuration and file decryption examples to verify functionality using OpenSSl.  

Scripts:

- **decrypt_openssl.sh** decrypts files encoded prior on the recording device
- **dev_configurator.sh** creates a JSON configuration file to be put on the SD card
- **hkdf_openssl_v1.sh** uses openssl to do HKDF key derivation matching the Mbed TLS implementation
- **test_cfg_secure_delete.sh** looks for leftover configuration data on the SD card after deletion


Normalizing decrypted audio in a desktop application afterwards (if necessary) like so:  
`ffmpeg -i rec_adpcm_ima_16k_adf_alcINTMAX_inmp441_30sec_test123.ima -af loudnorm=I=-5:LRA=1:TP=0 -f wav -acodec adpcm_ima_wav rec_adpcm_ima_16k_adf_alcINTMAX_inmp441_30sec_test123_loudnorm_I-5_LRA1_TP0.ima`  


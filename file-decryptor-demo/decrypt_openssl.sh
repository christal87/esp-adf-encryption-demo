#!/bin/bash

#Argon2 derived key goes here
#pw: 'correct horse battery staple', salt: '12345678'
#MASTER_KEY="56018ed4d63307f8bbaa4f57b16281e0715801f7e871914f4186a47a3bdaa647"
#pw: 'devoutly improper remedial surfacing', salt: '12345678'
MASTER_KEY="822805f57aeaf37c114e453b513aff2692895074839eb946c7c70a147c7be51b"

FILE_EXT_IN="enc"
FILE_EXT_OUT="opus"

#clean up before a rerun
rm ./rec_dec_openssl.${FILE_EXT_OUT}
rm ./rec_stripped.${FILE_EXT_IN}

#first 32 bytes are not audio data, we split them into two 16 byte strings: salt first, IV last 
EMBEDDED_SALT="$(head -c 32 rec.${FILE_EXT_IN} | head -c 16 | xxd -p)"
EMBEDDED_IV="$(head -c 32 rec.${FILE_EXT_IN} | tail -c 16 | xxd -p)"
echo "Salt embedded in file: ${EMBEDDED_SALT}"
echo "IV embedded in file: ${EMBEDDED_IV}"

#HKDF extract step using the embedded salt from encrypted file
PRK="$(echo -n ${MASTER_KEY} | xxd -r -p | openssl dgst -sha256 -mac HMAC -macopt hexkey:${EMBEDDED_SALT} | sed 's/^.* //')"

#Recover HKDF derived key using the master key and the current KDF key's salt
DERIVED_KEY="$(echo -n "01" | xxd -r -p | openssl dgst -sha256 -mac HMAC -macopt hexkey:${PRK} | sed 's/^.* //')"
echo "HKDF derived key was: ${DERIVED_KEY}"

#strip first 16 bytes (IV only)
#dd bs=16 skip=1 if=./rec.${FILE_EXT_IN} of=./rec_stripped.${FILE_EXT_IN}

#strip first 32 bytes (Salt & IV)
dd bs=32 skip=1 if=./rec.${FILE_EXT_IN} of=./rec_stripped.${FILE_EXT_IN}

#Recovered HKDF derived key (using stored IV) decrypts file
openssl enc -d -aes-256-cfb -in ./rec_stripped.${FILE_EXT_IN} -out rec_dec_openssl.${FILE_EXT_OUT} -K ${DERIVED_KEY} -iv ${EMBEDDED_IV}

#fixed key, IV from file
#openssl enc -d -aes-256-cfb -in ./rec_stripped.${FILE_EXT_IN} -out rec_dec_openssl.${FILE_EXT_OUT} -K 546869734973413136427974654B6579546869734973413136427974654B6579 -iv ${EMBEDDED_IV}

#correct key and iv length
#openssl enc -d -aes-256-cfb -in rec.ima -out rec_dec_openssl.ima -K 546869734973413136427974654B6579546869734973413136427974654B6579 -iv 546869734973416E496E697456656374

#1 byte longer key, openssl: "hex string is too long, ignoring excess", key gets stripped
#openssl enc -d -aes-256-cfb -in rec.ima -out rec_dec_openssl.ima -K 546869734973413136427974654B6579546869734973413136427974654B657931 -iv 546869734973416E496E697456656374

#2 bytes shorter key, openssl: "hex string is too short, padding with zero bytes to length", key gets padded
#openssl enc -d -aes-256-cfb -in rec.ima -out rec_dec_openssl.ima -K 546869734973413136427974654B6579546869734973413136427974654B -iv 546869734973416E496E697456656374

#2 bytes shorter iv, openssl: "hex string is too short, padding with zero bytes to length", key gets padded, but fatal error on ESP32 side
#MBEDTLS_ERR_CIPHER_BAD_INPUT_DATA error, mbed TLS encryption log on ESP32:
#E (2630) ENC_STREAM: Mbed TLS error code: -0x6100
#E (2640) ENC_STREAM: Mbed TLS error: Failed to set up context using given encryption IV!
#E (2650) AUDIO_ELEMENT: [enc_steam] AEL_STATUS_ERROR_OPEN,-1
#openssl enc -d -aes-256-cfb -in rec.ima -out rec_dec_openssl.ima -K 546869734973413136427974654B6579546869734973413136427974654B6579 -iv 546869734973416E496E69745665

#1 byte longer iv, openssl: "hex string is too long, ignoring excess", iv gets padded, but fatal error on ESP32 side
#MBEDTLS_ERR_CIPHER_FEATURE_UNAVAILABLE error, mbed TLS encryption log on ESP32:
#E (2640) ENC_STREAM: Mbed TLS error code: -0x6080
#E (2640) ENC_STREAM: Mbed TLS error: Failed to set up context using given encryption IV!
#E (2650) AUDIO_ELEMENT: [enc_steam] AEL_STATUS_ERROR_OPEN,-1
#openssl enc -d -aes-256-cfb -in rec.ima -out rec_dec_openssl.ima -K 546869734973413136427974654B6579546869734973413136427974654B6579 -iv 546869734973416E496E69745665637431
exit 0

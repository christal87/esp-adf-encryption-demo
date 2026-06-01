#!/bin/bash

#device ID (or friendly name)
DEV_ID="test_device"

#secret passphrase example
#PASSWORD="correct horse battery staple"
PASSWORD="devoutly improper remedial surfacing"

#TODO: get random salt
#salt must be at least 8 octets in length
PWD_SALT="12345678"

#MASTER_KEY="56018ed4d63307f8bbaa4f57b16281e0715801f7e871914f4186a47a3bdaa647"

#JSON template, file name and save path
JSON_TEMPLATE='{ "device_config": { "dev_id": "", "master_key": [] } }'
CONF_FILE="config.json"
CONF_PATH="./"

#Convert derived key hex string to a decimal byte array
hex_str2dec_arr() {
    local hex_string="$1"
    local decimal_array=()
    # Iterate over each pair of hex digits in the string
    for ((i=0; i<${#hex_string}; i+=2)); do
        # Convert each hex pair to a decimal value
        decimal_value=$((16#${hex_string:i:2}))
        decimal_array+=("$decimal_value")
    done
    #Join the array into a comma-separated string and enclose in brackets to make it JSON-compatible
    local json_array=$(IFS=, ; echo "[${decimal_array[*]}]")
    echo "$json_array"

}

echo "Key derivation in progress, please wait..."

#Argon2id based master key derivation which will be fed to the device (legacy, needs argon2 cli), "sensitive mode" parameters ops:4, mem: 2^20=1048576KiB
MASTER_KEY="$(echo -n $PASSWORD | argon2 $PWD_SALT -id -v 13 -t 4 -m 20 -p 1 -l 32 -r)"

#Argon2 based master key derivation which will be fed to the device (openssl v3 implementation), "sensitive mode" parameters opes4, mem: 2^20=1048576KiB
#MASTER_KEY="$(openssl kdf -kdfarg KDF=argon2id -kdfarg salt=${PWD_SALT} -kdfarg key=${PASSWORD} -kdfarg iterations=4 -kdfarg memcost=1048576)"

#Master key to JSON compatible array
M_KEY_DEC_JSON_ARR=$(hex_str2dec_arr "$MASTER_KEY")

echo -n "Derived master key: "
echo $MASTER_KEY
echo -n "Derived master key (dec arr): "
echo $M_KEY_DEC_JSON_ARR
echo -n "Generated salt: "
echo $PWD_SALT

#create config.json on SD card using jq cli
JSON_CONF=$(echo "$JSON_TEMPLATE" | jq --arg dev_id "$DEV_ID" --argjson master_key "$M_KEY_DEC_JSON_ARR" '.device_config.dev_id = $dev_id | .device_config.master_key = $master_key')

echo -n "JSON output to file: "
echo $JSON_CONF

echo $JSON_CONF > $CONF_PATH/$CONF_FILE

exit 0

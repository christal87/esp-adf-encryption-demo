#!/bin/bash

# Function to convert a hex string into binary (needed for input conversion)
hex_to_bin() {
    echo -n "$1" | xxd -r -p
}

# Function to perform the HKDF Extract phase
hkdf_extract() {
    local salt=$1
    local ikm=$2
    # Perform HMAC-SHA256(salt, ikm)
    hex_to_bin "$ikm" | openssl dgst -sha256 -mac HMAC -macopt hexkey:"$salt" | sed 's/^.* //'
}

# Function to perform the HKDF Expand phase
hkdf_expand() {
    local prk=$1
    local info=$2
    local out_len=$3

    local block_size=32  # SHA-256 output is 32 bytes
    local num_blocks=$(( (out_len + block_size - 1) / block_size ))

    local okm=""
    local prev_block=""

    for i in $(seq 1 "$num_blocks"); do
        # Counter for each block (starts from 1 as 0x01)
        counter=$(printf '%02x' $i)

        # Concatenate previous block, info, and counter
        input="$prev_block$info$counter"

        # Generate the next block with HMAC-SHA256(prk, input)
        next_block=$(echo -n "$input" | xxd -r -p | openssl dgst -sha256 -mac HMAC -macopt hexkey:"$prk" | sed 's/^.* //')

        # Append the block to the output key material (OKM)
        okm="$okm$next_block"

        # Store the block as the previous block for the next iteration
        prev_block="$next_block"
    done

    # Return the first `out_len` bytes of OKM
    echo "$okm" | cut -c -"$((out_len * 2))"
}

# Main function to run the HKDF using OpenSSL
hkdf_openssl() {
    local ikm=$1      # Input key material (hex)
    local salt=$2     # Salt (hex)
    local info=$3     # Info (hex, can be empty)
    local out_len=$4  # Output length (in bytes)

    # Step 1: HKDF Extract phase
    prk=$(hkdf_extract "$salt" "$ikm")
    echo "PRK: $prk"

    # Step 2: HKDF Expand phase (with zero-length info if not provided)
    okm=$(hkdf_expand "$prk" "$info" "$out_len")
    echo "Derived key (OKM): $okm"
}

# Example usage:
# Define your input keying material (ikm), salt, and desired key length (in bytes)
#ikm="536563757265486F737447656E4B6579446572697665644172676F6E325F3332"
ikm="546869734973413136427974654b6579546869734973413136427974654b6579"
salt="d00fbb6f18146abf7e0a2347ef4127d1"
info=""  # Zero-length info
#info="4578616d706c65496e666f"
out_len=32  # Desired output key length (in bytes)

# Run HKDF using the defined parameters
hkdf_openssl "$ikm" "$salt" "$info" "$out_len"

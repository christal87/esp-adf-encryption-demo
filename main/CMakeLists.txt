set(COMPONENT_SRCS "debug.c" "fs_management.c" "secure_storage.c" "device_config.c" "pw_secret_kdf.c" "random_iv_gen.c" "element_cb_sdcard_amr.c" "./modules/enc_audioelement.c")
set(COMPONENT_ADD_INCLUDEDIRS "." "./modules")

register_component()
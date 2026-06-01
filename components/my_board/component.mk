#
# "main" pseudo-component makefile.
#
# (Uses default behaviour of compiling all source files in directory, adding 'include' to include path.)

ifdef CONFIG_AUDIO_BOARD_CUSTOM
COMPONENT_ADD_INCLUDEDIRS += ./inmp441_driver
COMPONENT_SRCDIRS += ./inmp441_driver

COMPONENT_ADD_INCLUDEDIRS += ./esp32_wrover_kit
COMPONENT_SRCDIRS += ./esp32_wrover_kit
endif

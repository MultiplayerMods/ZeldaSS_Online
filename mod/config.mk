NAME := ZeldaSS_Online
PROGRAM_ID := 01002DA013484000
MODRELAY_NATIVE_TRANSPORT := 1
MODRELAY_IMGUI := 1
# ImGui keeps its memory in the module: 4 MiB.
MODRELAY_IMGUI_HEAP := 0x400000
# Emulator layout: <title>/<mod>/exefs/subsdk9.
OUT = $(DIST)/Emulator/$(NAME)/exefs

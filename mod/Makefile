# build.ps1 sets MODRELAY_SDK (find-modrelay.ps1).
MODRELAY_SDK ?= $(error MODRELAY_SDK manquant : lancez build.ps1 ou indiquez le dossier de ModRelay)
include config.mk
include $(MODRELAY_SDK)/backends/switch/module.mk

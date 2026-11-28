;
;  SPDX-License-Identifier: GPL-3.0-or-later
;

!define CURRENT_LANG ${LANG_ENGLISH}

# Strings to show in the installation log:
LangString RemovingOldVer ${CURRENT_LANG} "Removing previous version of ImageStudio..."
LangString RemoveOldVerFailed ${CURRENT_LANG} "Failed to remove previous version of ImageStudio."
LangString RemoveOldVerDone ${CURRENT_LANG} "Previous version of ImageStudio removed."

# Strings for the component selection dialog:
LangString SectionRemoveOldVer ${CURRENT_LANG} "Remove Old Version"
LangString SectionRemoveOldVerDesc ${CURRENT_LANG} "Remove previously installed ImageStudio $PrevVersion ($PrevBitness-bit). Other programs, such as Krita, are not affected."
LangString SectionFileAssoc ${CURRENT_LANG} "Add to Open With"
LangString SectionFileAssocDesc ${CURRENT_LANG} "Offer ImageStudio in the Explorer 'Open with' menu for image files. Your default programs (for example Krita for .kra files) are not changed."
LangString SectionMainDesc ${CURRENT_LANG} "${IS_PRODUCTNAME} ${KRITA_VERSION_DISPLAY}$\r$\n$\r$\nVersion: ${KRITA_VERSION}"

# Main dialog strings:
LangString ConfirmInstallPageHeader ${CURRENT_LANG} "Confirm Installation"
LangString ConfirmInstallPageDesc ${CURRENT_LANG} "Confirm installation of ${IS_PRODUCTNAME} ${KRITA_VERSION_DISPLAY}."
LangString DesktopIconPageDesc2 ${CURRENT_LANG} "You can choose whether to create a shortcut icon on the desktop for launching ImageStudio:"
LangString DesktopIconPageCheckbox ${CURRENT_LANG} "Create a desktop icon"
LangString ConfirmInstallPageDesc2 ${CURRENT_LANG} "Setup is ready to install ${IS_PRODUCTNAME} ${KRITA_VERSION_DISPLAY}. You may go back to review the install options before you continue.$\r$\n$\r$\n$_CLICK"

# Misc. message prompts:
LangString MsgRequireWin7 ${CURRENT_LANG} "${IS_PRODUCTNAME} ${KRITA_VERSION_DISPLAY} requires Windows 7 or above."
LangString Msg64bitOn32bit ${CURRENT_LANG} "You are running 32-bit Windows, but this installer installs the 64-bit version of ImageStudio, which can only be installed on 64-bit Windows."
LangString MsgSameVerReinstall ${CURRENT_LANG} "It appears that ${IS_PRODUCTNAME} ${KRITA_VERSION_DISPLAY} is already installed.$\nThis setup will reinstall it."
LangString MsgNewerAlreadyInstalled ${CURRENT_LANG} "It appears that a newer version of ImageStudio ($PrevVersion) is currently installed. If you want to downgrade ImageStudio to ${KRITA_VERSION_DISPLAY}, please uninstall the newer version manually before running this setup."
LangString MsgAppRunning ${CURRENT_LANG} "ImageStudio appears to be running. Please close ImageStudio before running this installer."
LangString MsgUninstallAppRunning ${CURRENT_LANG} "ImageStudio appears to be running. Please close ImageStudio before uninstalling."

!undef CURRENT_LANG

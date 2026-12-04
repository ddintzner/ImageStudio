;
;  SPDX-License-Identifier: GPL-3.0-or-later
;

!define CURRENT_LANG ${LANG_ENGLISH}

# Status line on the progress page
LangString RemovingOldVer ${CURRENT_LANG} "Removing the previous version"
LangString RemoveOldVerFailed ${CURRENT_LANG} "The previous version of ImageStudio could not be removed."
LangString StatusPreparing ${CURRENT_LANG} "Preparing"
LangString StatusCopying ${CURRENT_LANG} "Copying program files"
LangString StatusShortcuts ${CURRENT_LANG} "Adding shortcuts"
LangString StatusDone ${CURRENT_LANG} "Finishing up"
LangString UnStatusRemoving ${CURRENT_LANG} "Removing program files"
LangString UnStatusSettings ${CURRENT_LANG} "Removing your settings"

# Headings
LangString HeadingInstalling ${CURRENT_LANG} "Installing ImageStudio${U+2026}"
LangString HeadingUpdating ${CURRENT_LANG} "Updating ImageStudio${U+2026}"
LangString HeadingUninstalling ${CURRENT_LANG} "Uninstalling ImageStudio${U+2026}"

# Ready page
LangString LabelInstallLocation ${CURRENT_LANG} "Install location"
LangString LabelDesktopShortcut ${CURRENT_LANG} "Create a desktop shortcut"
LangString LinkLicense ${CURRENT_LANG} "Free software, GPL v3  ${U+00B7}  View license"
LangString ChooseFolder ${CURRENT_LANG} "Choose where to install ImageStudio"
LangString ButtonChange ${CURRENT_LANG} "Change${U+2026}"
LangString ButtonInstall ${CURRENT_LANG} "Install"
LangString ButtonUpdate ${CURRENT_LANG} "Update"
LangString MsgCloseToContinue ${CURRENT_LANG} "ImageStudio is open. Close it, then click Install again."

# Done pages
LangString ButtonClose ${CURRENT_LANG} "Close"
LangString ButtonLaunch ${CURRENT_LANG} "Launch"
LangString DoneInstalledHeading ${CURRENT_LANG} "ImageStudio is installed"
LangString DoneInstalledText ${CURRENT_LANG} "You can find it in the Start menu."
LangString DoneUninstalledHeading ${CURRENT_LANG} "ImageStudio was uninstalled"
LangString DoneUninstalledText ${CURRENT_LANG} "Thanks for trying it."

# Uninstall confirm page
LangString UnConfirmHeading ${CURRENT_LANG} "Uninstall ImageStudio?"
LangString UnConfirmText ${CURRENT_LANG} "This removes the app from this computer. Your images are not touched."
LangString UnRemoveSettings ${CURRENT_LANG} "Also remove my settings and brushes"
LangString ButtonCancel ${CURRENT_LANG} "Cancel"
LangString ButtonUninstall ${CURRENT_LANG} "Uninstall"
LangString MsgCloseToUninstall ${CURRENT_LANG} "ImageStudio is open. Close it, then click Uninstall again."

# Message boxes
LangString MsgRequireWin7 ${CURRENT_LANG} "ImageStudio ${KRITA_VERSION_DISPLAY} requires Windows 7 or above."
LangString Msg64bitOn32bit ${CURRENT_LANG} "You are running 32-bit Windows, but this installer installs the 64-bit version of ImageStudio, which can only be installed on 64-bit Windows."
LangString MsgNewerAlreadyInstalled ${CURRENT_LANG} "A newer version of ImageStudio ($PrevVersion) is already installed. To go back to ${KRITA_VERSION_DISPLAY}, uninstall the newer version first."

!undef CURRENT_LANG

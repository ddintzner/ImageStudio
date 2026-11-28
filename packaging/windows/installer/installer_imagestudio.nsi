#
#  SPDX-License-Identifier: GPL-3.0-or-later
#
# ImageStudio installer (NSIS).
#
# Based on Krita's installer script (packaging/windows/installer/installer_krita.nsi,
# by the Krita developers). Everything that identifies the installed program
# uses ImageStudio-only names, so that ImageStudio can be installed next to
# Krita without either installer, uninstaller or the running programs touching
# the other one:
#   * install folder:       %ProgramFiles%\ImageStudio
#   * registry:             HKLM\Software\ImageStudio
#   * uninstall entry:      ...\Uninstall\ImageStudio_x64
#   * file type ProgIDs:    ImageStudio.* (Krita.* is never written or removed)
#   * start menu / desktop: ImageStudio
#   * no Explorer shell extension is installed, so Krita's thumbnail and
#     property handlers for .kra files stay untouched.
# The installer only ever detects and removes previous ImageStudio installs.

!ifndef KRITA_INSTALLER_32 & KRITA_INSTALLER_64
	!error "Either one of KRITA_INSTALLER_32 or KRITA_INSTALLER_64 must be defined."
!endif
!ifdef KRITA_INSTALLER_32 & KRITA_INSTALLER_64
	!error "Only one of KRITA_INSTALLER_32 or KRITA_INSTALLER_64 should be defined."
!endif

!ifndef KRITA_PACKAGE_ROOT
	!error "KRITA_PACKAGE_ROOT should be defined and point to the root of the package files."
!endif

!ifdef KRITA_INSTALLER_64
	!define IS_INSTALLER_BITNESS 64
!else
	!define IS_INSTALLER_BITNESS 32
!endif

Unicode true
# Enabling DPI awareness creates awful CJK text in some sizes, so don't enable it.
ManifestDPIAware false

# Constants that can be overridden on the command line
!define /ifndef KRITA_VERSION "0.0.0.0"
!define /ifndef KRITA_VERSION_DISPLAY "test-version"
!define /ifndef KRITA_INSTALLER_OUTPUT_DIR ""
!ifdef KRITA_INSTALLER_64
	!define /ifndef KRITA_INSTALLER_OUTPUT_NAME "imagestudio_x64_setup.exe"
!else
	!define /ifndef KRITA_INSTALLER_OUTPUT_NAME "imagestudio_x86_setup.exe"
!endif

# Fixed constants
!if "${KRITA_INSTALLER_OUTPUT_DIR}" == ""
	!define IS_INSTALLER_OUTPUT "${KRITA_INSTALLER_OUTPUT_NAME}"
!else
	!define IS_INSTALLER_OUTPUT "${KRITA_INSTALLER_OUTPUT_DIR}\${KRITA_INSTALLER_OUTPUT_NAME}"
!endif
!define IS_PUBLISHER "ImageStudio contributors"
!define IS_COPYRIGHT "ImageStudio contributors. Based on Krita, (c) The Krita developers. GNU GPL v3 or later."
!define IS_REGKEY "Software\ImageStudio"
!ifdef KRITA_INSTALLER_64
	!define IS_PRODUCTNAME "ImageStudio (x64)"
	!define IS_UNINSTALL_REGKEY "ImageStudio_x64"
!else
	!define IS_PRODUCTNAME "ImageStudio (x86)"
	!define IS_UNINSTALL_REGKEY "ImageStudio_x86"
!endif
!define IS_EXE "imagestudio.exe"
!define IS_ICONS_DIR "$INSTDIR\icons"

VIProductVersion "${KRITA_VERSION}"
VIAddVersionKey "CompanyName" "${IS_PUBLISHER}"
VIAddVersionKey "FileDescription" "${IS_PRODUCTNAME} ${KRITA_VERSION_DISPLAY} Setup"
VIAddVersionKey "FileVersion" "${KRITA_VERSION}"
VIAddVersionKey "InternalName" "${KRITA_INSTALLER_OUTPUT_NAME}"
VIAddVersionKey "LegalCopyright" "${IS_COPYRIGHT}"
VIAddVersionKey "OriginalFileName" "${KRITA_INSTALLER_OUTPUT_NAME}"
VIAddVersionKey "ProductName" "${IS_PRODUCTNAME} ${KRITA_VERSION_DISPLAY} Setup"
VIAddVersionKey "ProductVersion" "${KRITA_VERSION}"

BrandingText "${IS_PRODUCTNAME} ${KRITA_VERSION}"

Name "${IS_PRODUCTNAME} ${KRITA_VERSION_DISPLAY}"
OutFile ${IS_INSTALLER_OUTPUT}
!ifdef KRITA_INSTALLER_64
	InstallDir "$PROGRAMFILES64\ImageStudio"
!else
	InstallDir "$PROGRAMFILES32\ImageStudio"
!endif
XPstyle on

ShowInstDetails show
ShowUninstDetails show

Var IsStartMenuFolder
Var CreateDesktopIcon

!include MUI2.nsh

!define MUI_ICON "imagestudio.ico"
!define MUI_UNICON "imagestudio.ico"
!define MUI_FINISHPAGE_NOAUTOCLOSE

# Installer pages
!insertmacro MUI_PAGE_WELCOME
!define MUI_LICENSEPAGE_CHECKBOX
!insertmacro MUI_PAGE_LICENSE "license_gpl-3.0.rtf"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!define MUI_STARTMENUPAGE_DEFAULTFOLDER "ImageStudio"
!define MUI_STARTMENUPAGE_REGISTRY_ROOT HKLM
!define MUI_STARTMENUPAGE_REGISTRY_KEY "${IS_REGKEY}"
!define MUI_STARTMENUPAGE_REGISTRY_VALUENAME "StartMenuFolder"
!define MUI_STARTMENUPAGE_NODISABLE
!insertmacro MUI_PAGE_STARTMENU ImageStudio $IsStartMenuFolder
Page Custom func_BeforeInstallPage_Init
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

# Uninstaller pages
!define MUI_PAGE_CUSTOMFUNCTION_PRE un.func_UninstallFirstpage_Init
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

# Languages
!insertmacro MUI_LANGUAGE "English"

!include Sections.nsh
!include LogicLib.nsh
!include x64.nsh
!include WinVer.nsh
!include WordFunc.nsh

!include "include\FileExists2.nsh"
!include "include\IsFileInUse.nsh"
!include "imagestudio_versions_detect.nsh"
!include "imagestudio_file_associations.nsh"

Var PrevVersion
Var PrevBitness
Var PrevInstallLocation

Section "$(SectionRemoveOldVer)" SEC_remove_old_version
	${If} $PrevInstallLocation != ""
	${AndIf} ${FileExists} "$PrevInstallLocation\uninstall.exe"
		push $R0
		DetailPrint "$(RemovingOldVer)"
		SetDetailsPrint listonly
		ExecWait "$PrevInstallLocation\uninstall.exe /S _?=$PrevInstallLocation" $R0
		${If} $R0 != 0
			${IfNot} ${Silent}
				MessageBox MB_OK|MB_ICONSTOP "$(RemoveOldVerFailed)"
			${EndIf}
			SetDetailsPrint both
			DetailPrint "$(RemoveOldVerFailed)"
			Abort
		${EndIf}
		Delete "$PrevInstallLocation\uninstall.exe"
		RMDir /REBOOTOK "$PrevInstallLocation"
		SetRebootFlag false
		SetDetailsPrint lastused
		DetailPrint "$(RemoveOldVerDone)"
		pop $R0
	${EndIf}
SectionEnd

Section "-Thing"
	SetOutPath $INSTDIR
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}" \
	                 "DisplayName" "${IS_PRODUCTNAME} ${KRITA_VERSION_DISPLAY}"
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}" \
	                 "UninstallString" "$\"$INSTDIR\uninstall.exe$\""
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}" \
	                 "QuietUninstallString" "$\"$INSTDIR\uninstall.exe$\" /S"
	WriteUninstaller $INSTDIR\uninstall.exe
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}" \
	                 "DisplayVersion" "${KRITA_VERSION}"
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}" \
	                 "DisplayIcon" "$\"${IS_ICONS_DIR}\imagestudio.ico$\",0"
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}" \
	                 "URLInfoAbout" "https://github.com/ddintzner/ImageStudio"
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}" \
	                 "InstallLocation" "$INSTDIR"
	WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}" \
	                 "Publisher" "${IS_PUBLISHER}"
	WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}" \
	                   "NoModify" 1
	WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}" \
	                   "NoRepair" 1
	# Registry entries used to detect this install from a later installer
	WriteRegStr HKLM "${IS_REGKEY}" "InstallLocation" "$INSTDIR"
	WriteRegStr HKLM "${IS_REGKEY}" "Version" "${KRITA_VERSION}"
!ifdef KRITA_INSTALLER_64
	WriteRegDWORD HKLM "${IS_REGKEY}" "x64" 1
!else
	DeleteRegValue HKLM "${IS_REGKEY}" "x64"
!endif
	WriteRegStr HKLM "${IS_REGKEY}" "InstallerLanguage" "$LANGUAGE"
SectionEnd

Section "${IS_PRODUCTNAME}" SEC_product_main
	File /r ${KRITA_PACKAGE_ROOT}\bin
	File /r ${KRITA_PACKAGE_ROOT}\lib
	File /r ${KRITA_PACKAGE_ROOT}\share
	File /r ${KRITA_PACKAGE_ROOT}\python
	CreateDirectory "${IS_ICONS_DIR}"
	File "/oname=${IS_ICONS_DIR}\imagestudio.ico" imagestudio.ico
	File "/oname=${IS_ICONS_DIR}\imagestudiofile.ico" imagestudiofile.ico
SectionEnd

Section "$(SectionFileAssoc)" SEC_file_assoc
	${ImageStudio_RegisterFileAssociation} "$INSTDIR\bin\${IS_EXE}"
SectionEnd

Section "-Main_Shortcuts"
	!insertmacro MUI_STARTMENU_WRITE_BEGIN ImageStudio
		CreateDirectory "$SMPROGRAMS\$IsStartMenuFolder"
		CreateShortcut "$SMPROGRAMS\$IsStartMenuFolder\ImageStudio.lnk" "$INSTDIR\bin\${IS_EXE}" "" "${IS_ICONS_DIR}\imagestudio.ico" 0
	!insertmacro MUI_STARTMENU_WRITE_END
	${If} $CreateDesktopIcon == 1
		CreateShortcut "$DESKTOP\ImageStudio.lnk" "$INSTDIR\bin\${IS_EXE}" "" "${IS_ICONS_DIR}\imagestudio.ico" 0
	${EndIf}
SectionEnd

Section "-Main_refreshShell"
	${RefreshShell}
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
	!insertmacro MUI_DESCRIPTION_TEXT ${SEC_remove_old_version} "$(SectionRemoveOldVerDesc)"
	!insertmacro MUI_DESCRIPTION_TEXT ${SEC_product_main} "$(SectionMainDesc)"
	!insertmacro MUI_DESCRIPTION_TEXT ${SEC_file_assoc} "$(SectionFileAssocDesc)"
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "un.Main_associate"
	${ImageStudio_UnregisterFileAssociation}
SectionEnd

Section "un.Main_Shortcuts"
	Delete "$DESKTOP\ImageStudio.lnk"
	!insertmacro MUI_STARTMENU_GETFOLDER ImageStudio $IsStartMenuFolder
	Delete "$SMPROGRAMS\$IsStartMenuFolder\ImageStudio.lnk"
	RMDir "$SMPROGRAMS\$IsStartMenuFolder"
SectionEnd

Section "un.${IS_PRODUCTNAME}"
	RMDir /r $INSTDIR\bin
	RMDir /r $INSTDIR\lib
	RMDir /r $INSTDIR\share
	RMDir /r $INSTDIR\python
	RMDir /r ${IS_ICONS_DIR}
SectionEnd

Section "un.Thing"
	DeleteRegKey HKLM "${IS_REGKEY}"
	DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}"
	Delete $INSTDIR\uninstall.exe
	RMDir /REBOOTOK $INSTDIR
SectionEnd

Section "un.Main_refreshShell"
	${RefreshShell}
SectionEnd

Function .onInit
	SetShellVarContext all
	!insertmacro SetSectionFlag ${SEC_product_main} ${SF_RO}
	!insertmacro SetSectionFlag ${SEC_product_main} ${SF_BOLD}
	!insertmacro SetSectionFlag ${SEC_remove_old_version} ${SF_RO}
	StrCpy $CreateDesktopIcon 1 # Create desktop icon by default
	${IfNot} ${AtLeastWin7}
		${IfNot} ${Silent}
			MessageBox MB_OK|MB_ICONSTOP "$(MsgRequireWin7)"
		${EndIf}
		Abort
	${EndIf}

!ifdef KRITA_INSTALLER_64
	${If} ${RunningX64}
		SetRegView 64
	${Else}
		${IfNot} ${Silent}
			MessageBox MB_OK|MB_ICONSTOP "$(Msg64bitOn32bit)"
		${EndIf}
		Abort
	${Endif}
!else
	${If} ${RunningX64}
		SetRegView 64
	${Endif}
!endif

	# Detect a previous ImageStudio install (never Krita)
	${DetectImageStudio} $PrevVersion $PrevBitness $PrevInstallLocation
	${If} $PrevVersion != ""
		push $R0
		${VersionCompare} "${KRITA_VERSION}" "$PrevVersion" $R0
		${If} $R0 == 0
			${IfNot} ${Silent}
				MessageBox MB_OK|MB_ICONINFORMATION "$(MsgSameVerReinstall)"
			${EndIf}
		${ElseIf} $R0 == 2
			${IfNot} ${Silent}
				MessageBox MB_OK|MB_ICONSTOP "$(MsgNewerAlreadyInstalled)"
			${EndIf}
			Abort
		${EndIf}
		!insertmacro SetSectionFlag ${SEC_remove_old_version} ${SF_SELECTED}
		${If} ${IsFileinUse} "$PrevInstallLocation\bin\${IS_EXE}"
			${IfNot} ${Silent}
				MessageBox MB_OK|MB_ICONEXCLAMATION "$(MsgAppRunning)"
			${EndIf}
			SetErrorLevel 10
			Abort
		${EndIf}
		pop $R0
	${Else}
		!insertmacro ClearSectionFlag ${SEC_remove_old_version} ${SF_SELECTED}
		SectionSetText ${SEC_remove_old_version} ""
	${EndIf}
FunctionEnd

Function un.onInit
	SetShellVarContext all
!ifdef KRITA_INSTALLER_64
	${If} ${RunningX64}
		SetRegView 64
	${Else}
		Abort
	${Endif}
!else
	${If} ${RunningX64}
		SetRegView 64
	${Endif}
!endif

	${If} ${Silent}
		${If} ${IsFileinUse} "$INSTDIR\bin\${IS_EXE}"
			SetErrorLevel 10
			Abort
		${EndIf}
	${EndIf}
FunctionEnd

Function un.func_UninstallFirstpage_Init
	${If} ${IsFileinUse} "$INSTDIR\bin\${IS_EXE}"
		${IfNot} ${Silent}
			MessageBox MB_OK|MB_ICONEXCLAMATION "$(MsgUninstallAppRunning)"
		${EndIf}
		SetErrorLevel 10
		Quit
	${EndIf}
FunctionEnd

Var hwndChkDesktopIcon

Function func_DesktopShortcutPage_CheckChange
	${NSD_GetState} $hwndChkDesktopIcon $CreateDesktopIcon
	${If} $CreateDesktopIcon == ${BST_CHECKED}
		StrCpy $CreateDesktopIcon 1
	${Else}
		StrCpy $CreateDesktopIcon 0
	${EndIf}
FunctionEnd

Function func_BeforeInstallPage_Init
	push $R0

	nsDialogs::Create 1018
	pop $R0
	${If} $R0 == error
		Abort
	${EndIf}
	!insertmacro MUI_HEADER_TEXT "$(ConfirmInstallPageHeader)" "$(ConfirmInstallPageDesc)"

	${NSD_CreateLabel} 0u 0u 300u 20u "$(DesktopIconPageDesc2)"
	pop $R0

	${NSD_CreateCheckbox} 0u 20u 300u 10u "$(DesktopIconPageCheckbox)"
	pop $hwndChkDesktopIcon
	${If} $CreateDesktopIcon == 1
		${NSD_Check} $hwndChkDesktopIcon
	${Else}
		${NSD_Uncheck} $hwndChkDesktopIcon
	${EndIf}
	${NSD_OnClick} $hwndChkDesktopIcon func_DesktopShortcutPage_CheckChange

	${NSD_CreateLabel} 0u 40u 300u 140u "$(ConfirmInstallPageDesc2)"
	pop $R0

	nsDialogs::Show

	pop $R0
FunctionEnd


# Strings
!include "translations\English.nsh"

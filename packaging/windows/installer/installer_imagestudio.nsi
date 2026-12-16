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
# The setup window is drawn at the system DPI, so that it stays sharp on
# scaled displays.
ManifestDPIAware true
RequestExecutionLevel admin
LoadLanguageFile "${NSISDIR}\Contrib\Language files\English.nlf"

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

Name "ImageStudio"
Caption "ImageStudio Setup"
UninstallCaption "Uninstall ImageStudio"
BrandingText " "
OutFile ${IS_INSTALLER_OUTPUT}
!ifdef KRITA_INSTALLER_64
	InstallDir "$PROGRAMFILES64\ImageStudio"
!else
	InstallDir "$PROGRAMFILES32\ImageStudio"
!endif
XPStyle on
Icon "imagestudio.ico"
UninstallIcon "imagestudio.ico"

# One window, no file list: the progress page goes straight on to "Done"
ShowInstDetails nevershow
ShowUninstDetails nevershow
AutoCloseWindow true
CompletedText "Finishing up"
InstProgressFlags smooth

Var CreateDesktopIcon
Var RemoveUserSettings
Var IsInstDirEdit
Var IsDesktopChk
Var IsWarnLabel
Var IsUnTotal
Var IsUnDone

!include Sections.nsh
!include LogicLib.nsh
!include x64.nsh
!include WinVer.nsh
!include WordFunc.nsh

!include "include\FileExists2.nsh"
!include "include\IsFileInUse.nsh"
!include "imagestudio_versions_detect.nsh"
!include "imagestudio_file_associations.nsh"
!include "imagestudio_ui.nsh"

!insertmacro IS_UI_FUNCTIONS ""
!insertmacro IS_UI_FUNCTIONS "un."

# Installer pages: ready -> progress -> done
Page custom func_ReadyPage_Create func_ReadyPage_Leave
Page instfiles "" func_ProgressPage_Show
Page custom func_DonePage_Create

# Uninstaller pages: confirm -> progress -> done
UninstPage custom un.func_ConfirmPage_Create un.func_ConfirmPage_Leave
UninstPage instfiles "" un.func_ProgressPage_Show
UninstPage custom un.func_DonePage_Create

Var PrevVersion
Var PrevBitness
Var PrevInstallLocation

!macro IS_Status TEXT
	SetDetailsPrint textonly
	DetailPrint "${TEXT}"
	SetDetailsPrint none
!macroend

Section "-RemoveOldVersion" SEC_remove_old_version
	${If} $PrevInstallLocation != ""
	${AndIf} ${FileExists} "$PrevInstallLocation\uninstall.exe"
		push $R0
		!insertmacro IS_Status "$(RemovingOldVer)"
		ExecWait "$PrevInstallLocation\uninstall.exe /S _?=$PrevInstallLocation" $R0
		${If} $R0 != 0
			${IfNot} ${Silent}
				MessageBox MB_OK|MB_ICONSTOP "$(RemoveOldVerFailed)"
			${EndIf}
			Abort
		${EndIf}
		Delete "$PrevInstallLocation\uninstall.exe"
		RMDir /REBOOTOK "$PrevInstallLocation"
		SetRebootFlag false
		pop $R0
	${EndIf}
SectionEnd

Section "-Thing"
	!insertmacro IS_Status "$(StatusPreparing)"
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

Section "-Main" SEC_product_main
	!insertmacro IS_Status "$(StatusCopying)"
	File /r ${KRITA_PACKAGE_ROOT}\bin
	File /r ${KRITA_PACKAGE_ROOT}\lib
	File /r ${KRITA_PACKAGE_ROOT}\share
	File /r ${KRITA_PACKAGE_ROOT}\python
	CreateDirectory "${IS_ICONS_DIR}"
	File "/oname=${IS_ICONS_DIR}\imagestudio.ico" imagestudio.ico
	File "/oname=${IS_ICONS_DIR}\imagestudiofile.ico" imagestudiofile.ico
SectionEnd

Section "-FileAssoc" SEC_file_assoc
	!insertmacro IS_Status "$(StatusShortcuts)"
	${ImageStudio_RegisterFileAssociation} "$INSTDIR\bin\${IS_EXE}"
SectionEnd

Section "-Main_Shortcuts"
	CreateShortcut "$SMPROGRAMS\ImageStudio.lnk" "$INSTDIR\bin\${IS_EXE}" "" "${IS_ICONS_DIR}\imagestudio.ico" 0
	${If} $CreateDesktopIcon == 1
		CreateShortcut "$DESKTOP\ImageStudio.lnk" "$INSTDIR\bin\${IS_EXE}" "" "${IS_ICONS_DIR}\imagestudio.ico" 0
	${EndIf}
SectionEnd

Section "-Main_refreshShell"
	${RefreshShell}
	!insertmacro IS_Status "$(StatusDone)"
SectionEnd

# Uninstaller: remove files folder by folder, so the bar moves steadily
Function un.IS_CountEntries
	# Stack in: folder, depth. Adds the number of entries to $IsUnTotal.
	Exch $1 ; depth
	Exch
	Exch $0 ; folder
	Push $2
	Push $3
	FindFirst $2 $3 "$0\*"
	${DoWhile} $3 != ""
		${If} $3 != "."
		${AndIf} $3 != ".."
			IntOp $IsUnTotal $IsUnTotal + 1
			${If} $1 > 0
			${AndIf} ${FileExists} "$0\$3\*"
				Push "$0\$3"
				IntOp $3 $1 - 1
				Push $3
				Call un.IS_CountEntries
			${EndIf}
		${EndIf}
		FindNext $2 $3
	${Loop}
	FindClose $2
	Pop $3
	Pop $2
	Pop $0
	Pop $1
FunctionEnd

Function un.IS_RemoveEntries
	# Stack in: folder, depth. Removes the folder, moving $IsUnBar along.
	Exch $1 ; depth
	Exch
	Exch $0 ; folder
	Push $2
	Push $3
	Push $4
	FindFirst $2 $3 "$0\*"
	${DoWhile} $3 != ""
		${If} $3 != "."
		${AndIf} $3 != ".."
			${If} ${FileExists} "$0\$3\*"
				${If} $1 > 0
					Push "$0\$3"
					IntOp $4 $1 - 1
					Push $4
					Call un.IS_RemoveEntries
				${Else}
					RMDir /r "$0\$3"
				${EndIf}
			${Else}
				Delete "$0\$3"
			${EndIf}
			IntOp $IsUnDone $IsUnDone + 1
			${If} $IsUnTotal > 0
				IntOp $4 $IsUnDone * 1000
				IntOp $4 $4 / $IsUnTotal
				SendMessage $IsUnBar ${PBM_SETPOS} $4 0
			${EndIf}
		${EndIf}
		FindNext $2 $3
	${Loop}
	FindClose $2
	RMDir /r "$0"
	Pop $4
	Pop $3
	Pop $2
	Pop $0
	Pop $1
FunctionEnd

Section "un.Main_associate"
	!insertmacro IS_Status "$(UnStatusRemoving)"
	${ImageStudio_UnregisterFileAssociation}
SectionEnd

Section "un.Main_Shortcuts"
	Delete "$DESKTOP\ImageStudio.lnk"
	Delete "$SMPROGRAMS\ImageStudio.lnk"
	# Start menu folder used by earlier ImageStudio installers
	ReadRegStr $0 HKLM "${IS_REGKEY}" "StartMenuFolder"
	${If} $0 != ""
		Delete "$SMPROGRAMS\$0\ImageStudio.lnk"
		RMDir "$SMPROGRAMS\$0"
	${EndIf}
SectionEnd

Section "un.${IS_PRODUCTNAME}"
	StrCpy $IsUnTotal 0
	StrCpy $IsUnDone 0
	${ForEach} $0 0 3 + 1
		${Select} $0
			${Case} 0
				StrCpy $1 "$INSTDIR\bin"
			${Case} 1
				StrCpy $1 "$INSTDIR\lib"
			${Case} 2
				StrCpy $1 "$INSTDIR\share"
			${Case} 3
				StrCpy $1 "$INSTDIR\python"
		${EndSelect}
		Push $1
		Push 2
		Call un.IS_CountEntries
	${Next}
	${ForEach} $0 0 3 + 1
		${Select} $0
			${Case} 0
				StrCpy $1 "$INSTDIR\bin"
			${Case} 1
				StrCpy $1 "$INSTDIR\lib"
			${Case} 2
				StrCpy $1 "$INSTDIR\share"
			${Case} 3
				StrCpy $1 "$INSTDIR\python"
		${EndSelect}
		Push $1
		Push 2
		Call un.IS_RemoveEntries
	${Next}
	RMDir /r ${IS_ICONS_DIR}
	SendMessage $IsUnBar ${PBM_SETPOS} 1000 0
SectionEnd

Section "un.Thing"
	DeleteRegKey HKLM "${IS_REGKEY}"
	DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\${IS_UNINSTALL_REGKEY}"
	Delete $INSTDIR\uninstall.exe
	RMDir /REBOOTOK $INSTDIR
SectionEnd

Section "un.UserSettings"
	# Only when asked for on the confirm page. Only ImageStudio's own
	# settings: Krita's settings and resources are never touched.
	${If} $RemoveUserSettings == 1
		!insertmacro IS_Status "$(UnStatusSettings)"
		SetShellVarContext current
		RMDir /r "$APPDATA\ImageStudio"
		RMDir /r "$LOCALAPPDATA\ImageStudio"
		Delete "$LOCALAPPDATA\imagestudio*rc"
		Delete "$LOCALAPPDATA\imagestudio*.log"
		SetShellVarContext all
	${EndIf}
SectionEnd

Section "un.Main_refreshShell"
	${RefreshShell}
	# Go straight on to the "Done" page (the uninstaller does not follow
	# AutoCloseWindow)
	SetAutoClose true
SectionEnd

Function .onInit
	SetShellVarContext all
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

	InitPluginsDir
	File "/oname=$PLUGINSDIR\license_gpl-3.0.rtf" license_gpl-3.0.rtf

	# Detect a previous ImageStudio install (never Krita)
	${DetectImageStudio} $PrevVersion $PrevBitness $PrevInstallLocation
	${If} $PrevVersion != ""
		push $R0
		${VersionCompare} "${KRITA_VERSION}" "$PrevVersion" $R0
		${If} $R0 == 2
			${IfNot} ${Silent}
				MessageBox MB_OK|MB_ICONSTOP "$(MsgNewerAlreadyInstalled)"
			${EndIf}
			Abort
		${EndIf}
		pop $R0
		!insertmacro SelectSection ${SEC_remove_old_version}
		StrCpy $INSTDIR $PrevInstallLocation
		StrCpy $IsHeading "$(HeadingUpdating)"
		# Silent installs can't ask to close the app; the window does it on
		# the first page instead.
		${If} ${Silent}
		${AndIf} ${IsFileinUse} "$PrevInstallLocation\bin\${IS_EXE}"
			SetErrorLevel 10
			Abort
		${EndIf}
	${Else}
		!insertmacro UnselectSection ${SEC_remove_old_version}
		StrCpy $IsHeading "$(HeadingInstalling)"
	${EndIf}
FunctionEnd

Function .onGUIInit
	Call IS_InitWindow
FunctionEnd

Function un.onGUIInit
	Call un.IS_InitWindow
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
	StrCpy $RemoveUserSettings 0
	StrCpy $IsHeading "$(HeadingUninstalling)"

	${If} ${Silent}
		${If} ${IsFileinUse} "$INSTDIR\bin\${IS_EXE}"
			SetErrorLevel 10
			Abort
		${EndIf}
	${EndIf}
FunctionEnd

# ---------------------------------------------------------------------------
# Installer: ready page
# ---------------------------------------------------------------------------

Function func_ReadyPage_Create
	Call IS_HideStockControls
	!insertmacro IS_BeginPage

	!insertmacro IS_Label $0 32 0 356 18 "$(LabelInstallLocation)" $IsFontBody ${IS_C_MUTED}

	# Borderless edit, vertically centered in a flat framed box (a plain
	# single-line edit can't center its text)
	!insertmacro IS_Ctl STATIC ${WS_CHILD}|${WS_VISIBLE}|${WS_BORDER} 0 32 22 262 28 ""
	Pop $0
	SetCtlColors $0 "" ${IS_C_EDIT_BG}
	!insertmacro IS_Ctl EDIT ${WS_CHILD}|${WS_VISIBLE}|${WS_TABSTOP}|${ES_AUTOHSCROLL} 0 41 27 246 18 "$INSTDIR"
	Pop $IsInstDirEdit
	SendMessage $IsInstDirEdit ${WM_SETFONT} $IsFontBody 1
	SetCtlColors $IsInstDirEdit ${IS_C_EDIT_TEXT} ${IS_C_EDIT_BG}
	${If} $PrevVersion != ""
		# Updates go into the existing install folder
		EnableWindow $IsInstDirEdit 0
	${EndIf}

	${If} $PrevVersion == ""
		!insertmacro IS_Button $0 302 22 86 28 "$(ButtonChange)" secondary func_ReadyPage_OnChange
	${EndIf}

	${NSD_CreateCheckbox} 0 0 0 0 ""
	Pop $IsDesktopChk
	!insertmacro IS_ScaleRect 32 64 16 16
	System::Call "user32::SetWindowPos(p $IsDesktopChk, p 0, i $IsX, i $IsY, i $IsW, i $IsH, i 0x14)"
	SetCtlColors $IsDesktopChk "" ${IS_C_BG}
	${If} $CreateDesktopIcon == 1
		${NSD_Check} $IsDesktopChk
	${EndIf}
	${NSD_OnClick} $IsDesktopChk func_ReadyPage_OnCheck
	!insertmacro IS_Ctl STATIC ${WS_CHILD}|${WS_VISIBLE}|${SS_NOTIFY}|${SS_NOPREFIX} 0 54 63 300 20 "$(LabelDesktopShortcut)"
	Pop $0
	SendMessage $0 ${WM_SETFONT} $IsFontBody 1
	SetCtlColors $0 ${IS_C_TEXT} ${IS_C_BG}
	${NSD_OnClick} $0 func_ReadyPage_OnCheckLabel

	!insertmacro IS_Label $IsWarnLabel 32 92 356 36 "$(MsgCloseToContinue)" $IsFontBody ${IS_C_WARN}
	ShowWindow $IsWarnLabel ${SW_HIDE}

	!insertmacro IS_Ctl STATIC ${WS_CHILD}|${WS_VISIBLE}|${SS_NOTIFY}|${SS_NOPREFIX}|${SS_CENTERIMAGE} 0 32 140 220 32 "$(LinkLicense)"
	Pop $0
	SendMessage $0 ${WM_SETFONT} $IsFontSmall 1
	SetCtlColors $0 ${IS_C_LINK} ${IS_C_BG}
	${NSD_OnClick} $0 func_ReadyPage_OnLicense

	${If} $PrevVersion != ""
		!insertmacro IS_Button $0 288 140 100 32 "$(ButtonUpdate)" primary func_ReadyPage_OnInstall
	${Else}
		!insertmacro IS_Button $0 288 140 100 32 "$(ButtonInstall)" primary func_ReadyPage_OnInstall
	${EndIf}

	nsDialogs::Show
FunctionEnd

Function func_ReadyPage_OnInstall
	Pop $0
	!insertmacro IS_Next
FunctionEnd

Function func_ReadyPage_OnChange
	Pop $0
	${NSD_GetText} $IsInstDirEdit $0
	nsDialogs::SelectFolderDialog "$(ChooseFolder)" "$0"
	Pop $0
	${If} $0 != error
	${AndIf} $0 != ""
		# Always install into an "ImageStudio" folder inside the chosen one
		${If} ${FileExists} "$0\bin\${IS_EXE}"
			${NSD_SetText} $IsInstDirEdit "$0"
		${Else}
			${NSD_SetText} $IsInstDirEdit "$0\ImageStudio"
		${EndIf}
	${EndIf}
FunctionEnd

Function func_ReadyPage_OnCheck
	Pop $0
	${NSD_GetState} $IsDesktopChk $0
	${If} $0 == ${BST_CHECKED}
		StrCpy $CreateDesktopIcon 1
	${Else}
		StrCpy $CreateDesktopIcon 0
	${EndIf}
FunctionEnd

Function func_ReadyPage_OnCheckLabel
	Pop $0
	${If} $CreateDesktopIcon == 1
		${NSD_Uncheck} $IsDesktopChk
		StrCpy $CreateDesktopIcon 0
	${Else}
		${NSD_Check} $IsDesktopChk
		StrCpy $CreateDesktopIcon 1
	${EndIf}
FunctionEnd

Function func_ReadyPage_OnLicense
	Pop $0
	ExecShell "open" "$PLUGINSDIR\license_gpl-3.0.rtf"
FunctionEnd

Function func_ReadyPage_Leave
	${NSD_GetText} $IsInstDirEdit $0
	${If} $0 == ""
		Abort
	${EndIf}
	StrCpy $INSTDIR $0
	${If} ${IsFileinUse} "$INSTDIR\bin\${IS_EXE}"
	${OrIf} ${IsFileinUse} "$PrevInstallLocation\bin\${IS_EXE}"
		ShowWindow $IsWarnLabel ${SW_SHOW}
		Abort
	${EndIf}
FunctionEnd

# ---------------------------------------------------------------------------
# Installer: progress and done pages
# ---------------------------------------------------------------------------

Function func_ProgressPage_Show
	Push 0
	Call IS_StyleProgressPage
FunctionEnd

Function func_DonePage_Create
	Call IS_HideStockControls
	!insertmacro IS_BeginPage
	Push "$(DoneInstalledHeading)"
	Push "$(DoneInstalledText)"
	Call IS_DoneContent
	!insertmacro IS_Button $0 184 140 96 32 "$(ButtonClose)" secondary func_DonePage_OnClose
	!insertmacro IS_Button $0 292 140 96 32 "$(ButtonLaunch)" primary func_DonePage_OnLaunch
	nsDialogs::Show
FunctionEnd

Function func_DonePage_OnClose
	Pop $0
	!insertmacro IS_Next
FunctionEnd

Function func_DonePage_OnLaunch
	Pop $0
	# Start the app through Explorer so that it does not run as administrator
	Exec '"$WINDIR\explorer.exe" "$INSTDIR\bin\${IS_EXE}"'
	!insertmacro IS_Next
FunctionEnd

# ---------------------------------------------------------------------------
# Uninstaller pages
# ---------------------------------------------------------------------------

Function un.func_ConfirmPage_Create
	Call un.IS_HideStockControls
	!insertmacro IS_BeginPage

	!insertmacro IS_Label $0 32 14 356 28 "$(UnConfirmHeading)" $IsFontHead ${IS_C_TEXT}
	!insertmacro IS_Label $0 32 42 356 36 "$(UnConfirmText)" $IsFontBody ${IS_C_MUTED}

	${NSD_CreateCheckbox} 0 0 0 0 ""
	Pop $IsDesktopChk
	!insertmacro IS_ScaleRect 32 86 16 16
	System::Call "user32::SetWindowPos(p $IsDesktopChk, p 0, i $IsX, i $IsY, i $IsW, i $IsH, i 0x14)"
	SetCtlColors $IsDesktopChk "" ${IS_C_BG}
	${NSD_OnClick} $IsDesktopChk un.func_ConfirmPage_OnCheck
	!insertmacro IS_Ctl STATIC ${WS_CHILD}|${WS_VISIBLE}|${SS_NOTIFY}|${SS_NOPREFIX} 0 54 85 330 20 "$(UnRemoveSettings)"
	Pop $0
	SendMessage $0 ${WM_SETFONT} $IsFontBody 1
	SetCtlColors $0 ${IS_C_TEXT} ${IS_C_BG}
	${NSD_OnClick} $0 un.func_ConfirmPage_OnCheckLabel

	!insertmacro IS_Label $IsWarnLabel 32 108 356 28 "$(MsgCloseToUninstall)" $IsFontBody ${IS_C_WARN}
	ShowWindow $IsWarnLabel ${SW_HIDE}

	!insertmacro IS_Button $0 176 140 100 32 "$(ButtonCancel)" secondary un.func_ConfirmPage_OnCancel
	!insertmacro IS_Button $0 288 140 100 32 "$(ButtonUninstall)" primary un.func_ConfirmPage_OnUninstall

	nsDialogs::Show
FunctionEnd

Function un.func_ConfirmPage_OnCheck
	Pop $0
	${NSD_GetState} $IsDesktopChk $0
	${If} $0 == ${BST_CHECKED}
		StrCpy $RemoveUserSettings 1
	${Else}
		StrCpy $RemoveUserSettings 0
	${EndIf}
FunctionEnd

Function un.func_ConfirmPage_OnCheckLabel
	Pop $0
	${If} $RemoveUserSettings == 1
		${NSD_Uncheck} $IsDesktopChk
		StrCpy $RemoveUserSettings 0
	${Else}
		${NSD_Check} $IsDesktopChk
		StrCpy $RemoveUserSettings 1
	${EndIf}
FunctionEnd

Function un.func_ConfirmPage_OnCancel
	Pop $0
	System::Call "user32::PostMessageW(p $HWNDPARENT, i ${WM_COMMAND}, p 2, p 0)"
FunctionEnd

Function un.func_ConfirmPage_OnUninstall
	Pop $0
	!insertmacro IS_Next
FunctionEnd

Function un.func_ConfirmPage_Leave
	${If} ${IsFileinUse} "$INSTDIR\bin\${IS_EXE}"
		ShowWindow $IsWarnLabel ${SW_SHOW}
		Abort
	${EndIf}
FunctionEnd

Function un.func_ProgressPage_Show
	Push 1
	Call un.IS_StyleProgressPage
FunctionEnd

Function un.func_DonePage_Create
	Call un.IS_HideStockControls
	!insertmacro IS_BeginPage
	Push "$(DoneUninstalledHeading)"
	Push "$(DoneUninstalledText)"
	Call un.IS_DoneContent
	!insertmacro IS_Button $0 292 140 96 32 "$(ButtonClose)" primary un.func_DonePage_OnClose
	nsDialogs::Show
FunctionEnd

Function un.func_DonePage_OnClose
	Pop $0
	!insertmacro IS_Next
FunctionEnd


# Strings
!include "translations\English.nsh"

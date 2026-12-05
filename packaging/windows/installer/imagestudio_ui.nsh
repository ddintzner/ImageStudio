#
#  SPDX-License-Identifier: GPL-3.0-or-later
#
# ImageStudio setup window.
#
# Replaces the classic multi-page NSIS wizard with one compact dark window:
# the app icon, name and version sit at the top of the window, and each step
# (ready / progress / done) only swaps the area below it. There is no
# file-by-file log. Everything is done with nsDialogs and plain Win32 calls
# through the System plug-in, so no extra NSIS plug-ins are needed.
#
# All sizes below are in pixels at 100% scaling (96 DPI); they are scaled to
# the system DPI at run time (the installer is DPI aware).

!include nsDialogs.nsh
!include WinMessages.nsh

# Window size (client area) and layout
!define IS_WIN_W 420
!define IS_WIN_H 290
!define IS_PAGE_Y 96
!define IS_PAGE_H 194

# Colors (RRGGBB for SetCtlColors)
!define IS_C_BG "26282C"
!define IS_C_TEXT "E8E8E8"
!define IS_C_MUTED "9AA0A8"
!define IS_C_EDIT_BG "1C1E21"
!define IS_C_EDIT_TEXT "D6D9DD"
!define IS_C_ACCENT "2F8CF0"
!define IS_C_LINK "5AA8FF"
!define IS_C_BTN2 "3A3D42"
!define IS_C_BTN2_TEXT "E4E6E9"
!define IS_C_OK "2FB36B"
!define IS_C_WARN "F0A030"
# Same colors as COLORREF (0x00BBGGRR) for Win32 calls
!define IS_CREF_BG 0x002C2826
!define IS_CREF_TRACK 0x00423D3A
!define IS_CREF_ACCENT 0x00F08C2F

# Control IDs of the controls we add to the main window
!define IS_ID_LOGO 2001
!define IS_ID_NAME 2002
!define IS_ID_VERSION 2003

!define /ifndef SS_ICON 0x00000003
!define /ifndef WS_BORDER 0x00800000
!define /ifndef STM_SETIMAGE 0x0172
!define /ifndef PBM_SETRANGE32 0x0406
!define /ifndef PBM_SETPOS 0x0402
!define /ifndef PBM_SETBARCOLOR 0x0409
!define /ifndef PBM_SETBKCOLOR 0x2001
!define /ifndef EM_SETMARGINS 0x00D3

Var IsDpi
Var IsT
Var IsX
Var IsY
Var IsW
Var IsH
Var IsFontTitle
Var IsFontHead
Var IsFontBody
Var IsFontSmall
Var IsFontBtn
Var IsFontCheck
Var IsDlg
Var IsHeading
Var IsUnBar

# Scale a 96-DPI pixel value into $IsT
!macro IS_Scale VAL
	IntOp $IsT ${VAL} * $IsDpi
	IntOp $IsT $IsT / 96
!macroend

# Scale X Y W H into $IsX $IsY $IsW $IsH
!macro IS_ScaleRect X Y W H
	!insertmacro IS_Scale ${X}
	StrCpy $IsX $IsT
	!insertmacro IS_Scale ${Y}
	StrCpy $IsY $IsT
	!insertmacro IS_Scale ${W}
	StrCpy $IsW $IsT
	!insertmacro IS_Scale ${H}
	StrCpy $IsH $IsT
!macroend

# Create an nsDialogs control on the current page at a 96-DPI rect.
# Leaves the new HWND on the stack, like nsDialogs::CreateControl.
!macro IS_Ctl CLASS STYLE EXSTYLE X Y W H TEXT
	!insertmacro IS_ScaleRect ${X} ${Y} ${W} ${H}
	nsDialogs::CreateControl ${CLASS} ${STYLE} ${EXSTYLE} $IsX $IsY $IsW $IsH `${TEXT}`
!macroend

# A text label. FONT is one of the $IsFont* variables, COLOR an IS_C_* value.
!macro IS_Label OUT X Y W H TEXT FONT COLOR
	!insertmacro IS_Ctl STATIC ${WS_CHILD}|${WS_VISIBLE}|${SS_NOPREFIX} 0 ${X} ${Y} ${W} ${H} `${TEXT}`
	Pop ${OUT}
	SendMessage ${OUT} ${WM_SETFONT} ${FONT} 1
	SetCtlColors ${OUT} ${COLOR} ${IS_C_BG}
!macroend

# Clip a control to a rounded rectangle; uses $IsW/$IsH of the last IS_Ctl.
!macro IS_Round HWND RADIUS
	Push $0
	Push $1
	Push $2
	IntOp $0 $IsW + 1
	IntOp $1 $IsH + 1
	!insertmacro IS_Scale ${RADIUS}
	System::Call "gdi32::CreateRoundRectRgn(i 0, i 0, i r0, i r1, i $IsT, i $IsT)p.r2"
	System::Call "user32::SetWindowRgn(p ${HWND}, p r2, i 1)"
	Pop $2
	Pop $1
	Pop $0
!macroend

# A flat, rounded push button made from a clickable label.
# KIND is "primary" (blue) or "secondary" (gray). CALLBACK runs on click.
!macro IS_Button OUT X Y W H TEXT KIND CALLBACK
	!insertmacro IS_Ctl STATIC ${WS_CHILD}|${WS_VISIBLE}|${SS_CENTER}|${SS_CENTERIMAGE}|${SS_NOTIFY}|${SS_NOPREFIX} 0 ${X} ${Y} ${W} ${H} `${TEXT}`
	Pop ${OUT}
	SendMessage ${OUT} ${WM_SETFONT} $IsFontBtn 1
	!if "${KIND}" == "primary"
		SetCtlColors ${OUT} FFFFFF ${IS_C_ACCENT}
	!else
		SetCtlColors ${OUT} ${IS_C_BTN2_TEXT} ${IS_C_BTN2}
	!endif
	!insertmacro IS_Round ${OUT} ${H}
	${NSD_OnClick} ${OUT} ${CALLBACK}
!macroend

# Start a new page in the window. Leaves the page HWND in $IsDlg.
!macro IS_BeginPage
	nsDialogs::Create 1018
	Pop $IsDlg
	${If} $IsDlg == error
		Abort
	${EndIf}
	SetCtlColors $IsDlg "" ${IS_C_BG}
!macroend

# Advance to the next page, as if the (hidden) Next button was clicked.
# Posted rather than sent: on the last page this ends the program, which must
# not happen while still inside the nsDialogs click callback.
!macro IS_Next
	System::Call "user32::PostMessageW(p $HWNDPARENT, i 0x408, p 1, p 0)"
!macroend

# Create a child control on the main window (not on a page), at a 96-DPI rect.
!macro IS_ParentCtl OUT CLASS TEXT STYLE ID X Y W H
	!insertmacro IS_ScaleRect ${X} ${Y} ${W} ${H}
	System::Call "user32::CreateWindowExW(i 0, w '${CLASS}', w '${TEXT}', i ${STYLE}, i $IsX, i $IsY, i $IsW, i $IsH, p $HWNDPARENT, p ${ID}, p 0, p 0)p.s"
	Pop ${OUT}
!macroend

# Functions shared by the installer (PREFIX "") and uninstaller (PREFIX "un.")
!macro IS_UI_FUNCTIONS PREFIX

# Move every stock control of the main window (Back/Next/Cancel, branding
# text, separator lines, the old header) out of sight. Only the page area
# (1018) and our own header controls stay. Called on every page, because NSIS
# shows and enables its buttons again on page changes.
Function ${PREFIX}IS_HideStockControls
	Push $0
	Push $1
	Push $2
	StrCpy $0 0
	${Do}
		FindWindow $0 "" "" $HWNDPARENT $0
		${If} $0 == 0
			${Break}
		${EndIf}
		System::Call "user32::GetDlgCtrlID(p r0)i.r1"
		System::Call "user32::GetClassNameW(p r0, w .r2, i ${NSIS_MAX_STRLEN})"
		# "#32770" is the page itself (custom or progress page): keep it
		${If} $1 != 1018
		${AndIf} $2 != "#32770"
		${AndIf} $1 != ${IS_ID_LOGO}
		${AndIf} $1 != ${IS_ID_NAME}
		${AndIf} $1 != ${IS_ID_VERSION}
			ShowWindow $0 ${SW_HIDE}
			System::Call "user32::SetWindowPos(p r0, p 0, i -3000, i -3000, i 0, i 0, i 0x15)"
		${EndIf}
	${Loop}
	Pop $2
	Pop $1
	Pop $0
FunctionEnd

# Set up the window once: size, colors, dark title bar, fonts and header.
Function ${PREFIX}IS_InitWindow
	Push $0
	Push $1
	Push $2
	Push $3
	Push $4
	Push $5
	Push $6
	Push $7
	Push $8

	# System DPI (the installer is system DPI aware)
	System::Call "user32::GetDC(p 0)p.r0"
	System::Call "gdi32::GetDeviceCaps(p r0, i 90)i.r1"
	System::Call "user32::ReleaseDC(p 0, p r0)"
	${If} $1 < 96
		StrCpy $1 96
	${EndIf}
	StrCpy $IsDpi $1

	CreateFont $IsFontTitle "Segoe UI Semibold" 16 600
	CreateFont $IsFontHead "Segoe UI Semibold" 11 600
	CreateFont $IsFontBody "Segoe UI" 9 400
	CreateFont $IsFontSmall "Segoe UI" 8 400
	CreateFont $IsFontBtn "Segoe UI Semibold" 9 600
	CreateFont $IsFontCheck "Marlett" 20 400

	# Dark native title bar (Windows 10 2004+ / 11) and, on Windows 11, a
	# caption color that matches the window. Ignored on older Windows.
	System::Call "dwmapi::DwmSetWindowAttribute(p $HWNDPARENT, i 20, *i 1, i 4)"
	System::Call "dwmapi::DwmSetWindowAttribute(p $HWNDPARENT, i 35, *i ${IS_CREF_BG}, i 4)"

	SetCtlColors $HWNDPARENT "" ${IS_C_BG}

	# Resize the window so its client area is IS_WIN_W x IS_WIN_H, centered
	System::Call "*(i,i,i,i)p.r2"
	System::Call "user32::GetWindowRect(p $HWNDPARENT, p r2)"
	System::Call "*$2(i.r3, i.r4, i.r5, i.r6)"
	IntOp $5 $5 - $3
	IntOp $6 $6 - $4
	System::Call "user32::GetClientRect(p $HWNDPARENT, p r2)"
	System::Call "*$2(i, i, i.r7, i.r8)"
	System::Free $2
	IntOp $5 $5 - $7 ; frame width
	IntOp $6 $6 - $8 ; frame height
	!insertmacro IS_Scale ${IS_WIN_W}
	IntOp $5 $5 + $IsT
	!insertmacro IS_Scale ${IS_WIN_H}
	IntOp $6 $6 + $IsT
	System::Call "user32::GetSystemMetrics(i 0)i.r3"
	System::Call "user32::GetSystemMetrics(i 1)i.r4"
	IntOp $3 $3 - $5
	IntOp $3 $3 / 2
	IntOp $4 $4 - $6
	IntOp $4 $4 / 2
	System::Call "user32::SetWindowPos(p $HWNDPARENT, p 0, i r3, i r4, i r5, i r6, i 0x14)"

	# The page area fills the window below the header
	GetDlgItem $0 $HWNDPARENT 1018
	!insertmacro IS_ScaleRect 0 ${IS_PAGE_Y} ${IS_WIN_W} ${IS_PAGE_H}
	System::Call "user32::SetWindowPos(p r0, p 0, i $IsX, i $IsY, i $IsW, i $IsH, i 0x14)"

	Call ${PREFIX}IS_HideStockControls

	# Header: icon, product name, version
	# 0x50000043 = WS_CHILD|WS_VISIBLE|SS_ICON|SS_CENTERIMAGE
	!insertmacro IS_ParentCtl $0 STATIC "" 0x50000043 ${IS_ID_LOGO} 32 24 56 56
	SetCtlColors $0 "" ${IS_C_BG}
	!insertmacro IS_Scale 56
	System::Call "kernel32::GetModuleHandleW(p 0)p.r1"
	System::Call "user32::LoadImageW(p r1, p 103, i 1, i $IsT, i $IsT, i 0)p.r1"
	SendMessage $0 ${STM_SETIMAGE} 1 $1

	# 0x50000080 = WS_CHILD|WS_VISIBLE|SS_NOPREFIX
	!insertmacro IS_ParentCtl $0 STATIC "ImageStudio" 0x50000080 ${IS_ID_NAME} 102 26 300 32
	SendMessage $0 ${WM_SETFONT} $IsFontTitle 1
	SetCtlColors $0 ${IS_C_TEXT} ${IS_C_BG}

	!insertmacro IS_ParentCtl $0 STATIC "Version ${KRITA_VERSION_DISPLAY}  ${U+00B7}  ${IS_INSTALLER_BITNESS}-bit" 0x50000080 ${IS_ID_VERSION} 103 58 300 18
	SendMessage $0 ${WM_SETFONT} $IsFontSmall 1
	SetCtlColors $0 ${IS_C_MUTED} ${IS_C_BG}

	Pop $8
	Pop $7
	Pop $6
	Pop $5
	Pop $4
	Pop $3
	Pop $2
	Pop $1
	Pop $0
FunctionEnd

# Restyle the built-in progress page: no log, no "Show details" button,
# a heading ($IsHeading), one line of status text and a thin flat bar.
# With OWN_BAR != 0 the built-in bar is hidden and a second bar, driven by
# the script through $IsUnBar, is shown instead (used by the uninstaller,
# whose RMDir /r calls would otherwise leave the built-in bar standing still).
Function ${PREFIX}IS_StyleProgressPage
	Exch $9 ; OWN_BAR
	Push $0
	Push $1
	Push $2

	Call ${PREFIX}IS_HideStockControls

	FindWindow $0 "#32770" "" $HWNDPARENT
	SetCtlColors $0 "" ${IS_C_BG}

	# Hide everything on the page except the status text and the bar
	StrCpy $1 0
	${Do}
		FindWindow $1 "" "" $0 $1
		${If} $1 == 0
			${Break}
		${EndIf}
		System::Call "user32::GetDlgCtrlID(p r1)i.r2"
		${If} $2 != 1006
		${AndIf} $2 != 1004
			ShowWindow $1 ${SW_HIDE}
		${EndIf}
	${Loop}

	# Heading
	!insertmacro IS_ScaleRect 32 20 356 26
	System::Call "user32::CreateWindowExW(i 0, w 'STATIC', w '$IsHeading', i 0x50000080, i $IsX, i $IsY, i $IsW, i $IsH, p r0, p 0, p 0, p 0)p.r1"
	SendMessage $1 ${WM_SETFONT} $IsFontHead 1
	SetCtlColors $1 ${IS_C_TEXT} ${IS_C_BG}

	# Status line
	GetDlgItem $1 $0 1006
	!insertmacro IS_ScaleRect 32 46 356 20
	System::Call "user32::SetWindowPos(p r1, p 0, i $IsX, i $IsY, i $IsW, i $IsH, i 0x14)"
	SendMessage $1 ${WM_SETFONT} $IsFontBody 1
	SetCtlColors $1 ${IS_C_MUTED} ${IS_C_BG}

	# Bar: flat (no visual style), accent on a dark track, rounded ends
	GetDlgItem $1 $0 1004
	${If} $9 != 0
		ShowWindow $1 ${SW_HIDE}
		!insertmacro IS_ScaleRect 32 82 356 6
		System::Call "user32::CreateWindowExW(i 0, w 'msctls_progress32', w '', i 0x50000001, i $IsX, i $IsY, i $IsW, i $IsH, p r0, p 0, p 0, p 0)p.r1"
		StrCpy $IsUnBar $1
		SendMessage $1 ${PBM_SETRANGE32} 0 1000
	${Else}
		!insertmacro IS_ScaleRect 32 82 356 6
		System::Call "user32::SetWindowPos(p r1, p 0, i $IsX, i $IsY, i $IsW, i $IsH, i 0x14)"
	${EndIf}
	System::Call "uxtheme::SetWindowTheme(p r1, w ' ', w ' ')"
	SendMessage $1 ${PBM_SETBARCOLOR} 0 ${IS_CREF_ACCENT}
	SendMessage $1 ${PBM_SETBKCOLOR} 0 ${IS_CREF_TRACK}
	!insertmacro IS_Round $1 6

	Pop $2
	Pop $1
	Pop $0
	Pop $9
FunctionEnd

# "Done" page: a green check, a heading and a line of text.
# Stack in: heading, text.
Function ${PREFIX}IS_DoneContent
	Exch $1 ; text
	Exch
	Exch $0 ; heading
	Push $2
	!insertmacro IS_Label $2 32 22 32 34 "a" $IsFontCheck ${IS_C_OK}
	!insertmacro IS_Label $2 72 22 316 24 "$0" $IsFontHead ${IS_C_TEXT}
	!insertmacro IS_Label $2 72 46 316 20 "$1" $IsFontBody ${IS_C_MUTED}
	Pop $2
	Pop $0
	Pop $1
FunctionEnd

!macroend

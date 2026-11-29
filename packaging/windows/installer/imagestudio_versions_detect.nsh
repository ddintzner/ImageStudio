#
#  SPDX-License-Identifier: MIT
#
# Detection of a previous ImageStudio install.
# Adapted from krita_versions_detect.nsh of the Krita Shell Extension
# (https://github.com/alvinhochun/KritaShellExtension, MIT license,
# Copyright (c) 2016-2022 Alvin Wong). Unlike the original, this only looks at
# ImageStudio's own registry key and never detects or removes Krita.

!macro DetectImageStudio_Macro VersionOut BitsOut InstallLocationOut
	push $0
	push $1
	StrCpy $1 0

	SetRegView 64

	ClearErrors
	ReadRegStr $0 HKLM "Software\ImageStudio" "Version"
	${If} ${Errors}
		StrCpy $1 1
	${EndIF}
	push $0

	ReadRegDWORD $0 HKLM "Software\ImageStudio" "x64"
	${If} $0 == 1
		push 64
	${Else}
		push 32
	${EndIf}

	ClearErrors
	ReadRegStr $0 HKLM "Software\ImageStudio" "InstallLocation"
	${If} ${Errors}
		StrCpy $1 1
	${EndIF}
	push $0

	SetRegView lastused
	${If} $1 == 1
		# Has Error
		pop $1
		pop $1
		pop $1
		pop $1
		pop $0
		StrCpy ${VersionOut} ""
		StrCpy ${BitsOut} ""
		StrCpy ${InstallLocationOut} ""
	${Else}
		exch 3
		pop $1
		exch 3
		pop $0
		pop ${VersionOut}
		pop ${InstallLocationOut}
		pop ${BitsOut}
	${EndIf}
!macroEnd
!define DetectImageStudio '!insertmacro DetectImageStudio_Macro'

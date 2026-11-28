#
#  SPDX-License-Identifier: MIT
#
# File type registration for ImageStudio.
# Adapted from krita_shell_integration.nsh of the Krita Shell Extension
# (https://github.com/alvinhochun/KritaShellExtension, MIT license,
# Copyright (c) 2016-2022 Alvin Wong).
#
# Side-by-side rules (ImageStudio must never disturb an installed Krita):
#   * only ImageStudio.* ProgIDs and ImageStudio's own keys are written;
#   * file extensions only get an "Open with" entry (OpenWithProgIds), their
#     default program, content type and shell extension keys are not touched;
#   * the uninstaller removes exactly what was written here, never whole
#     extension keys such as HKCR\.kra.

!macro RefreshShell_Macro
	# SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr)
	System::Call "shell32.dll::SHChangeNotify(i 0x08000000, i 0, i 0, i 0)"
!macroend
!define RefreshShell '!insertmacro RefreshShell_Macro'

# Image types ImageStudio offers to open ("Open with" only)
!macro ForEachImageType_Macro _var
	!ifdef ForEachImageType_inBlock
		!error "Previous ForEachImageType not closed"
	!endif
	!define ForEachImageType_inBlock
	Push ""
	Push ".jpg"
	Push ".jpeg"
	Push ".png"
	Push ".gif"
	Push ".tif"
	Push ".tiff"
	Push ".psd"
	Push ".xcf"
	Push ".exr"
	Push ".bmp"
	Push ".webp"
	Push ".heif"
	Push ".heic"
	Push ".avif"
	Push ".jxl"
	Push ".kra"
	Push ".krz"
	Push ".ora"
	${Do}
		Pop "${_var}"
		${If} "${_var}" == ""
			${Break}
		${EndIf}
!macroend
!define ForEachImageType "!insertmacro ForEachImageType_Macro"

!macro EndForEachImageType_Macro
	!ifndef ForEachImageType_inBlock
		!error "EndForEachImageType when not in block"
	!endif
	${Loop}
	!undef ForEachImageType_inBlock
!macroend
!define EndForEachImageType "!insertmacro EndForEachImageType_Macro"

!macro ImageStudio_RegisterFileAssociation_Macro ExePath
	# ProgID used for all image types ImageStudio can open
	WriteRegStr HKCR "ImageStudio.Image" "" "Image (ImageStudio)"
	WriteRegStr HKCR "ImageStudio.Image" "FriendlyTypeName" "Image (ImageStudio)"
	WriteRegStr HKCR "ImageStudio.Image\DefaultIcon" "" "$\"${IS_ICONS_DIR}\imagestudiofile.ico$\",0"
	WriteRegStr HKCR "ImageStudio.Image\shell\open\command" "" "$\"${ExePath}$\" $\"%1$\""
	WriteRegStr HKCR "ImageStudio.Image\shell\open" "FriendlyAppName" "ImageStudio"

	# "Open with" entries
	Push $0
	${ForEachImageType} $0
		WriteRegStr HKCR "$0\OpenWithProgIds" "ImageStudio.Image" ""
	${EndForEachImageType}
	Pop $0

	# Default Programs registration (lets the user pick ImageStudio in
	# Settings > Apps > Default apps, without taking over any file type)
	WriteRegStr HKLM "${IS_REGKEY}\Capabilities" "ApplicationName" "ImageStudio"
	WriteRegStr HKLM "${IS_REGKEY}\Capabilities" "ApplicationDescription" "Free and open source image editor."
	Push $0
	${ForEachImageType} $0
		WriteRegStr HKLM "${IS_REGKEY}\Capabilities\FileAssociations" "$0" "ImageStudio.Image"
	${EndForEachImageType}
	Pop $0
	WriteRegStr HKLM "Software\RegisteredApplications" "ImageStudio" "${IS_REGKEY}\Capabilities"

	# Application registration
	WriteRegStr HKCR "Applications\${IS_EXE}" "FriendlyAppName" "ImageStudio"
	WriteRegStr HKCR "Applications\${IS_EXE}\shell\open" "FriendlyAppName" "ImageStudio"
	WriteRegStr HKCR "Applications\${IS_EXE}\shell\open\command" "" "$\"${ExePath}$\" $\"%1$\""
	Push $0
	${ForEachImageType} $0
		WriteRegStr HKCR "Applications\${IS_EXE}\SupportedTypes" "$0" ""
	${EndForEachImageType}
	Pop $0
!macroend
!define ImageStudio_RegisterFileAssociation '!insertmacro ImageStudio_RegisterFileAssociation_Macro'

!macro ImageStudio_UnregisterFileAssociation_Macro
	Push $0
	${ForEachImageType} $0
		DeleteRegValue HKCR "$0\OpenWithProgIds" "ImageStudio.Image"
	${EndForEachImageType}
	Pop $0
	DeleteRegValue HKLM "Software\RegisteredApplications" "ImageStudio"
	DeleteRegKey HKLM "${IS_REGKEY}\Capabilities"
	DeleteRegKey HKCR "Applications\${IS_EXE}"
	DeleteRegKey HKCR "ImageStudio.Image"
!macroend
!define ImageStudio_UnregisterFileAssociation '!insertmacro ImageStudio_UnregisterFileAssociation_Macro'

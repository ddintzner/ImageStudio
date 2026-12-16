/*
 *  SPDX-FileCopyrightText: 2026 ImageStudio contributors
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */
#include "KoDocumentPathHook.h"

namespace {
KoDocumentPathHook *s_hook = nullptr;
}

KoDocumentPathHook::~KoDocumentPathHook()
{
    if (s_hook == this) s_hook = nullptr;
}

KoDocumentPathHook *KoDocumentPathHook::instance()
{
    return s_hook;
}

void KoDocumentPathHook::setInstance(KoDocumentPathHook *hook)
{
    s_hook = hook;
}

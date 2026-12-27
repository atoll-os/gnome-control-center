/*
 * Copyright (C) 2026 The Atoll authors
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include <adwaita.h>

G_BEGIN_DECLS

#define CC_TYPE_ALERTS_PAGE (cc_alerts_page_get_type ())
G_DECLARE_FINAL_TYPE (CcAlertsPage, cc_alerts_page, CC, ALERTS_PAGE, AdwNavigationPage)

gboolean cc_alerts_page_is_supported (void);

CcAlertsPage *cc_alerts_page_new (void);

G_END_DECLS

#pragma once
/* K10 only. Calibration staging ends at B3000, stock APRS starts at DE000.
 * The K1 vault would overwrite the K10 GPS map. */
#define GOGU_APRS_VAULT_BASE 0x000D2000u
#define GOGU_APRS_LOG_BASE   0x000D6000u
#define GOGU_APRS_LOG_END    0x000DE000u
_Static_assert(GOGU_APRS_VAULT_BASE >= 0xB3000u &&
               GOGU_APRS_LOG_END - GOGU_APRS_LOG_BASE == 8u*4096u,
               "K10 APRS partition");

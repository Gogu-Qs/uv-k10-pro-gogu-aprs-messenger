/* CASIC AID-INI. Encode a signed rational as the high word of binary64.
 * 20 fraction bits suffice for coarse position and represent all integer
 * seconds of a GPS week exactly. No software double library on the M0+. */
static uint32_t gps_r8(int32_t value, uint32_t scale)
{
    if (!value) return 0;
    uint32_t n = value < 0 ? 0u - (uint32_t)value : (uint32_t)value;
    uint32_t bits = ((uint32_t)value & 0x80000000u) | (1022u << 20);
    while (n < scale) { n <<= 1; bits -= 1u << 20; }
    while (n >= 2*scale) { scale <<= 1; bits += 1u << 20; }
    for (unsigned mask = 1u << 20; mask; mask >>= 1) {
        if (n >= scale) { bits += mask; n -= scale; }
        n <<= 1;
    }
    return bits;
}

/* Word zero holds two padding bytes then BA CE on the little-endian MCU. */
static uint32_t gps_sum(const uint32_t *data, unsigned words)
{
    uint32_t sum = 0;
    while (words) sum += data[words--];
    return sum;
}
static uint32_t aid[17];
static void gps_build_aid(uint32_t utc)
{
    uint32_t gps = utc - 315964800u + 18u; /* GPS-UTC offset, update at a leap second */
    memset(aid, 0, sizeof(aid));
    aid[0] = 0xceba0000u;
    aid[1] = 0x010b0038u;
    aid[9] = gps_r8(gps % 604800u, 1);
    aid[12] = 0x5ef9ccd9u; /* (10 seconds * speed of light)^2 */
    aid[15] = (gps / 604800u) | (2u << 24);
    if (utc - lastGps.utc <= 86400u) {
        aid[3] = gps_r8(lastGps.lat, 1000000);
        aid[5] = gps_r8(lastGps.lon, 1000000);
        aid[7] = gps_r8(lastGps.alt, 1);
        aid[11] = 0x501502f9u; /* (100 km)^2 */
        aid[15] |= lastGps.alt ? 0x21000000u : 0x61000000u;
    }
    aid[16] = gps_sum(aid, 15);
}

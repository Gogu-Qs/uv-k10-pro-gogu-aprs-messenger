/* PY32F071 backup domain. Poll from the 500 ms task; a missing crystal
 * must never block boot. Counter holds UTC seconds since 1970. */
static unsigned month_days(unsigned y, unsigned m)
{
    static const uint8_t days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return days[m-1]+(m==2 && !(y%4));
}
static uint32_t gps_epoch(void)
{
    unsigned y=gGps.year, m=gGps.month;
    if (!gGps.timeValid || y<2020 || y>2099 || !m || m>12 ||
        !gGps.day || gGps.day>month_days(y,m)) return 0;
    unsigned days=365*(y-2000)+(y-1997)/4+gGps.day-1;
    while (--m) days+=month_days(y,m);
    return 946684800u+days*86400u+gGps.hour*3600u+gGps.min*60u+gGps.sec;
}
static void calendar(unsigned days, unsigned *year, unsigned *month, unsigned *day)
{
    unsigned y=2000,m=1;
    while(days>=365u+!(y%4)) { days-=365u+!(y%4); y++; }
    while(days>=month_days(y,m)) { days-=month_days(y,m); m++; }
    *year=y; *month=m; *day=days;
}
static void rtc_start(void)
{
    RCC->APBENR1 |= RCC_APBENR1_PWREN | RCC_APBENR1_RTCAPBEN;
    PWR->CR1 |= PWR_CR1_DBP;
    RCC->BDCR |= RCC_BDCR_LSEON;
    PWR->CR1 &= ~PWR_CR1_DBP;
}
static void rtc_poll(void)
{
    static bool synced;
    gps_save_position();
    if (!(RCC->BDCR & RCC_BDCR_LSERDY)) return;
    if (!synced) {
        if ((RCC->BDCR & RCC_BDCR_RTCSEL) > RCC_BDCR_RTCSEL_0) return;
        PWR->CR1 |= PWR_CR1_DBP;
        RCC->BDCR |= RCC_BDCR_RTCSEL_0 | RCC_BDCR_RTCEN;
        RTC->CRL &= ~RTC_CRL_RSF;
        PWR->CR1 &= ~PWR_CR1_DBP;
        synced=true;
        return;
    }
    const uint32_t ready=RTC_CRL_RSF|RTC_CRL_RTOFF;
    if ((RTC->CRL & ready)!=ready) return;
    uint32_t hi=RTC->CNTH, now=(hi<<16)|RTC->CNTL;
    if (hi!=RTC->CNTH) return;
    if (gGps.state==GPS_STATE_FIX) {
        uint32_t epoch=gps_epoch();
        if (!epoch || epoch-now+1u<=2u) return;
        PWR->CR1 |= PWR_CR1_DBP;
        RTC->CRL |= RTC_CRL_CNF;
        RTC->PRLH=0;
        RTC->PRLL=32767;
        RTC->CNTH=epoch>>16;
        RTC->CNTL=epoch&65535;
        RTC->CRL &= ~RTC_CRL_CNF;
        PWR->CR1 &= ~PWR_CR1_DBP;
    } else if (now>=1577836800u && now<4102444800u) {
        unsigned secs=now%86400u, days=(now-946684800u)/86400u;
        utc_seconds=now-1451606400u;
        time_tick=SCHEDULER_GetTick10ms();
        gGps.hour=secs/3600; gGps.min=secs/60%60; gGps.sec=secs%60;
        unsigned y,m;
        calendar(days,&y,&m,&days);
        gGps.year=y; gGps.month=m; gGps.day=days+1; gGps.timeValid=true;
    }
}

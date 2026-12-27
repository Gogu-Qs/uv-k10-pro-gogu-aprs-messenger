# UV-K10 Pro GOGU APRS Messenger

Quansheng UV-K10 Pro için GOGUFW APRS Messenger 0.1.3 kaynak kodu. Bu sürüm GPS destekli APRS mesajlaşma, otomatik beacon, ACK takibi ve paket günlüğü içerir. Temel alınan yerel firmware revizyonu `415ebb0` idi. Git üzerinden derleme yapıldığında cihazın sistem bilgileri ekranında derlenen commit kimliği görünür.

## Firmware derleme

CMake 3.22 veya üstü, Ninja, Python 3 ve Arm GNU Toolchain gereklidir. Derleme için `arm-none-eabi-gcc` 15.2.1 kullanıldı. Firmware dahili flash sınırına çok yakın olduğundan derleyici sürümü önemlidir.

```sh
cmake --preset Fusion
cmake --build --preset Fusion --parallel
```

UV Studio için firmware ve asset paketini içeren dosya `build/Fusion/f4hwn.fusion.bin` yolunda oluşur. [CHIRP modülü](GoguAprs_K10Pro_0_1_3.py) bu sürümle birlikte kullanılabilir.

## Uygulamalar

Uygulamalar ayrı derlenir ve UV Studio uygulama yöneticisiyle yüklenir. FM VFO ile FM Memory arasında geçiş için ikisini de kurun.

| Uygulama | Kaynak | Derleme çıktısı |
| --- | --- | --- |
| Search | [search](App/apps/search/) | Search.app |
| FM Memory | [fmmemory](App/apps/fmmemory/) | FMMemory.app |
| FM VFO | [fmvfo](App/apps/fmvfo/) | FMVFO.app |
| Spectrum GG | [spectrum](App/apps/spectrum/) | Spectrum.app |

Proje kökünden Bash ile çalıştırın. Çıktılar her uygulamanın kendi klasörüne yazılır.

```bash
for app in search fmvfo fmmemory spectrum; do
    (cd "App/apps/$app" && bash build.sh) || exit 1
done
```

## Testler

Bilgisayardaki testler için AddressSanitizer ve UndefinedBehaviorSanitizer destekli C derleyicisi gereklidir. Önce firmware'i derleyin.

```sh
bash tests/aprs/run-k10.sh
bash tests/gps/run.sh
bash tests/spectrum/run.sh
```

Harici Fusion uygulamalarının uyumluluk kontrolü için yerel `archive/apps/v8.0.0/` klasörü kullanılır. Bu arşiv olmadan yalnızca o kontrol atlanır. Testler gerçek telsizde RF, GPS ve ekran doğrulamasının yerini tutmaz.

## Kaynak ve lisans

Proje F4HWN Fusion 8.0.0 UV-K10 Pro çalışmasına dayanır. DualTachyon, Egzumer, muzkr, Armel (F4HWN) ve Johan Denoyer (F4WAT) katkıları için [NOTICE](NOTICE) dosyasına bakın. [Apache 2.0 lisansı](LICENSE) ve bileşenlerin kendi lisans bildirimleri korunmuştur. [APRS simge kaynakları](tests/aprs/assets/APRS_SYMBOL_COPYRIGHT.md) ve [Spectrum uyarlama notları](App/apps/spectrum/README.md) ayrıca belgelenmiştir.

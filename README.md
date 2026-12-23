# PIC16F887 BLDC İtki Test Düzeneği (KOU MKT-308)

Kocaeli Üniversitesi Mekatronik Mühendisliği **MKT-308 Mikrodenetleyiciler** dersi kapsamında geliştirilen; **PIC16F887** tabanlı fırçasız motor (BLDC) itki test düzeneği ve **KISS/BLHeli_32 ESC telemetri** çözümleme sistemi.

## Özellikler
- **PIC16F887 @ 20 MHz (CCS C):** 4 kesme (`Timer2`, `CCP1`, `RDA`, `RB/IOC`), bloklamasız ana döngü, durum makinesi, donanımsal WDT, `SLEEP` + `RB4` uyandırma.
- **50 Hz ESC Kontrolü & Telemetri:** `RC2/CCP1` ile `1000–2000 µs` PWM; `MM74HC125N` 2:1 RX çoklayıcı ile `115200 baud` KISS telemetri (`CRC-8`, RPM, sıcaklık) ve PC CLI paylaşımı.
- **İtki Ölçümü & Kalıcılık:** `HX711` + 5 kg load cell (hareketli ortalama `FILTER 1/4/8`, `SCALE=438`), dahili EEPROM (`0xA5` magic + `CRC-8`).
- **Arayüz & Güvenlik:** Paralel `LCD 1602A`, 5 buton, `E-01..E-04` hata korumaları, `10 Hz` CSV çıktısı.
- **Otomasyon & Analiz:** Python ile otomatik tablolu/grafikli Excel raporu ve MATLAB sistem tanımlama betiği.

## Dosyalar
| Dosya | Açıklama |
| :--- | :--- |
| `pic16f887_thrust_stand_lcd.c` | PIC16F887 ana yazılımı (CCS C) |
| `esc_kiss_sim.c` | Proteus benzetimi için sanal KISS ESC telemetri üreteci (`PIC16F628A`) |
| `log_thrust_to_excel.py` | Canlı seri port (`115200 8N1`) → CSV ve 4 grafikli Excel raporu |
| `motor_sys_identification.m` | MATLAB `PWM → RPM` transfer fonksiyonu ve `c_T · RPM²` fit kodu |
| `BREADBOARD_BAGLANTI_TABLOSU.md` | Gerçek donanım pin-pin bağlantı tablosu |
| `OLCUM_TABLOLARI.md` | Derleyici, osiloskop, kalibrasyon, filtre ve güç ölçümleri |
| `CHANGELOG.md` | Sürüm geçmişi (`v1.0.0` → `v1.2.0`) |
| `thrust_test_run1.csv` / `MKT308_Thrust_Test_Run1.xlsx` | Örnek gerçek donanım test çıktıları |

## Hızlı Kullanım
```powershell
# Canlı test başlatıp CSV + Excel raporu üretme
python log_thrust_to_excel.py --port COM10 --start

# Var olan bir CSV kaydını grafikli Excel'e dönüştürme
python log_thrust_to_excel.py --from-log thrust_test_run1.csv
```

> **Güvenlik:** Motor/ESC yalnızca harici 4S pilden beslenir; ESC'nin `+5 V` BEC kablosu mikrodenetleyiciye bağlanmaz, sadece tek noktadan ortak `GND` paylaşılır.

## Lisans
Bu proje [LICENSE](LICENSE) dosyasında belirtilen lisans ile sunulmaktadır.

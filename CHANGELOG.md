# Changelog

Bu dosyada **KOU MKT-308 PIC16F887 BLDC İtki Test Düzeneği** projesinin sürüm geçmişi yer alır.

## [v2.2.0] — 2026-12-24
### Düzeltmeler (`pic16f887_thrust_stand_lcd.c`)
- **`RESET` sahte `FAULT,E-01` hatası düzeltildi:** `cli_execute(line, now_ms)` artık `get_ms()` yerine ana döngünün `now_ms` değerini kullanır; `ST_IDLE` ve `ST_RUN` timeout kontrollerine `unsigned int32` taşma (underflow) koruması (`now_ms >= last_hx_ms`, `now_ms >= last_kiss_ms`) eklendi.
- **`SLEEP` uyandırma koruması eklendi:** `RB4` (`START`) ile uykudan uyanırken tuş bırakılana kadar beklenip `btn_events` ve debounce sayaçları sıfırlanır; uyanır uyanmaz yanlışlıkla `ST_RUN` başlatılması önlendi.

### Eklenenler & İyileştirmeler
- **`log_thrust_to_excel.py`:** 2 sayfalı Excel raporu (`Ozet_ve_Grafikler` + `Test_Verileri` Excel tablosu), canlı formüllü KPI/PWM özetleri, 4 yerleşik çizgi grafik, `\x00`/boşluk UART parazit temizliği ve `START\r` satır sonu düzeltmesi.
- **`motor_sys_identification.m`:** `PWM → RPM` 1. ve 2. derece transfer fonksiyonu ile `c_T · RPM²` itki modeli betiği.
- **`OLCUM_TABLOLARI.md`:** Derleyici (`ROM %98`, `RAM %62`), Proteus osiloskop (`RA4 = 2,00 ms`, `RA5 = 38,75 µs / %3,88 CPU`), `680 g` kalibrasyon (`SCALE = 438`), `FILTER 1/4/8`, `IDLE (35 mA)` / `SLEEP (9 mA)` ve sağlamlık test sonuçları.
- **`BREADBOARD_BAGLANTI_TABLOSU.md`:** Gerçek donanım (`MM74HC125N`, `LCD 1602A`, `Aocoda RC 70A`, `HX711`, `CP2102`) pin-pin bağlantı tablosu.
- **`esc_kiss_sim.c` & `README.md`:** Proteus sanal KISS ESC simülatörü ve proje özeti eklendi.

---

## [v2.1.0] — 2026-12-23
### Donanım Doğrulama (İlk Gerçek Breadboard Kurulumu)
- `PIC16F887` (`K150` programlama, `HS`, `WDT=ON`, `PWRT=ON`, `MCLR=ON`, `BOR=ON`, `LVP=OFF`) gerçek breadboard üzerinde çalıştırıldı.
- `MM74HC125N` 2:1 UART RX çoklayıcı (`BSS138` olmadan) `115200 baud`'da hem PC CLI hem `Aocoda RC 70A` KISS telemetrisinde doğrulandı.
- `Aocoda RC 70A` ESC 3D modundan tek yönlü (`1000–2000 µs`) moda alınarak canlı RPM ve sıcaklık akışı elde edildi.
- `680 g` referans kütleyle `HX711` kalibrasyonu (`SCALE: 420 → 432 → 438`) yapıldı ve EEPROM'a kaydedildi.
- `thrust_test_run1.csv` (`100` örnek, 10 Hz) ve `MKT308_Thrust_Test_Run1.xlsx` üretildi.

---

## [v2.0.0] — 2026-12-16
### İlk Çalışan Benzetim Sürümü (Proteus 8.16)
- `PIC16F887` bloklamasız 4-bit HD44780 LCD sürücüsü (`PORTD`, 1 byte/ms), 4 kesme (`TIMER2`, `CCP1`, `RDA`, `RB`), EEPROM (`0xA5` magic + `CRC-8`), WDT ve `SLEEP` mimarisi oluşturuldu.
- `esc_kiss_sim.c` (`PIC16F628A`) sanal KISS ESC simülatörü ve `MKT308_BLDC_Thrust_Stand.pdsprj` şeması doğrulandı.
- Temel `log_thrust_to_excel.py` CSV/XLSX aracı eklendi.

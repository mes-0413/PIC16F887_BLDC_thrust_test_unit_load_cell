# MKT-308 — Ölçüm ve Doğrulama Tabloları

**Proje:** PIC16F887 Tabanlı BLDC İtki Test Düzeneği ve ESC Telemetri Çözümleme Sistemi  
**Kaynaklar:** CCS C `.STA`/`.LST`, Proteus 8.16 sanal osiloskop, gerçek breadboard + 3D baskı düzenek (`COM10`, `115200 8N1`).

> [!NOTE]
> Bu dosyadaki tüm sayılar doğrudan derleyici çıktılarından, Proteus ekran görüntülerinden veya gerçek donanım ölçümlerinden alınmıştır. Henüz ölçülmeyen değerler `___` olarak bırakılmıştır.

---

## 1. Derleyici ve Bellek Kullanımı (İster A2)

| Parametre | Değer | Kapasite | Oran |
| :--- | :---: | :---: | :---: |
| Derleyici | CCS C (`Ccsc.exe`) | — | `0 Errors, 0 Warnings` |
| **ROM** (program belleği) | `8.038` word | `8.192` word | **%98** *(fragman dahil `8.104` / %99)* |
| **RAM** (`main()` düzeyi) | `230` byte | `368` byte | **%62** |
| **RAM** (en kötü durum / worst case) | `276` byte | `368` byte | **%75** |
| **Stack** (donanım yığını) | `1` | `8` | **%12,5** |

---

## 2. Zaman Tabanı ve `Timer2` ISR Süresi (İster B1 & B4)

`Fosc = 20 MHz` → komut çevrimi `Tcy = 4 / 20 MHz = 0,200 µs`.  
`Timer2`: `T2_DIV_BY_4`, `PR2 = 249`, `postscaler = 5` → `5.000.000 / 4 / 250 / 5 = 1000,000 Hz`.

| Ölçüm | Teorik / Assembly Hesabı | Proteus 8.16 Osiloskop | Gerçek Lab Osiloskobu | Hata / CPU % |
| :--- | :---: | :---: | :---: | :---: |
| **`RA4` yarı periyot** (`B1`) | `1,000 ms` | **`1,00 ms`** *(2,0 kare × 0,5 ms/div)* | `___ ms` | **%0,00** *(benzetim)* |
| **`RA4` tam periyot** (`B1`) | `2,000 ms` (`500,0 Hz`) | **`2,00 ms`** *(4,0 kare × 0,5 ms/div)* | `___ ms` | **%0,00** *(benzetim)* |
| **`RA5` ISR gövde — boşta** (`B4`) | `197 Tcy` = **`39,4 µs`** | **`38,75 µs`** *(10 µs/div, Cursor: `0,00 → 38,75 µs`)* | `___ µs` | **%3,88 CPU** *(fark: `0,65 µs` / %1,65)* |
| **`RA5` ISR gövde — en kötü durum** | `333 Tcy` = **`66,6 µs`** *(4 buton eşzamanlı)* | — | — | **%6,66 CPU** |

*(Assembly aralığı: [pic16f887_thrust_stand_lcd.lst](pic16f887_thrust_stand_lcd.lst) adres `0x05A1..0x0614`.)*

> **Rapor cümle şablonu (Bölüm 4, B4):**  
> *"Timer2 kesmesi 1,000 ms periyotla çalışmaktadır; `RA4` üzerinde Proteus 8.16 sanal osiloskobunda 2,00 ms tam periyot (500,0 Hz) ölçülmüştür (**%0,00 sapma**). Assembly çevrim hesabına göre `timer2_isr()` gövdesi boşta 197 Tcy = **39,4 µs** (**%3,94 CPU**), en kötü durumda 333 Tcy = **66,6 µs** (**%6,66 CPU**) sürmektedir; Proteus 8.16 sanal osiloskobunda (`10 µs/div`, Cursor) `RA5` darbe genişliği **38,75 µs** (**%3,88 CPU**) olarak ölçülmüştür (hesap–ölçüm farkı yalnızca **0,65 µs / %1,65**). (Gerçek laboratuvar osiloskobu ölçümü: `___ µs`.)"*

---

## 3. HX711 + 5 kg Load Cell Kalibrasyon Tablosu

Referans kütle: **`680 g`** (en üst civata hizasında asılı, `TARE` boşta alındıktan sonra, `1000 µs` motor duruyorken 25 örnek ortalaması, `FILT=4`).

| Adım | `SCALE` Değeri | Örnek Sayısı | Ort. Okunan (`g`) | Mutlak Hata (`g`) | Bağıl Hata (%) | Not |
| :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| 1 | `420` *(fabrika)* | `25` | `699,68` | `+19,68` | **+%2,89** | `699–700 g` aralığı |
| 2 | `432` | `25` | `688,80` | `+8,80` | **+%1,29** | `688–690 g` aralığı |
| 3 | **`438`** *(güncel)* | — | *(EEPROM'a kaydedildi)* | — | — | `FACTORY` yapılmadıkça kalıcı |

Kalibrasyon formülü: `SCALE_yeni = SCALE_eski × (W_okunan / W_gerçek)`.

### 3.1. Hareketli Ortalama Filtre Karşılaştırması (`FILTER 1 / 4 / 8`)

Koşullar: Yüksüz (boş düzenek, `TARE` sonrası), `SCALE=438`, `10 SPS` (`100 ms/örnek`), her pencere için `45` örnek (`1000 µs`) + `180` örnek (`1100 µs`) = **`225` örnek** (toplam **`675` örnek**, [filter_comparison.json](filter_comparison.json)).

| Filtre Penceresi (`N`) | Örnek (`n`) | Yüksüz Ort. (`g`) | Std. Sapma (`g`) | Min–Maks (`g`) | Peak-to-Peak (`g`) | Teorik Basamak Gecikmesi (`10 SPS`) |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **`FILTER 1`** | `225` | `0,00` | `0,000` | `0–0` | `0` | **`100 ms`** *(1 örnek)* |
| **`FILTER 4`** *(varsayılan)* | `225` | `0,00` | `0,000` | `0–0` | `0` | **`400 ms`** *(4 örnek)* |
| **`FILTER 8`** | `225` | `0,00` | `0,000` | `0–0` | `0` | **`800 ms`** *(8 örnek)* |

> **Mühendislik yorumu:** Yüksüz ve titreşimsiz koşulda `HX711` gürültüsü `< 1 g` (`< 438` ham sayı) kaldığı ve negatif değerler `0`'a kırpıldığı için üç pencerede de gürültü `0,000 g` ölçülmüştür. Tepki hızı ve titreşim sönümleme dengesi nedeniyle **`FILTER 4` (`400 ms`)** varsayılan olarak seçilmiştir. *(Yük altında veya `1300 µs` motor titreşiminde fark daha belirgin gözlenir.)*

---

## 4. Gerçek Donanım İtki ve Telemetri Testi (`thrust_test_run1.csv`)

Koşullar: 3D baskı düzenek, `Aocoda RC 70A` ESC (3D kapalı, `1000–2000 µs`), `A2212 2450KV` (14 kutup), 4S Li-ion, `SCALE=438`, `MAXPWM=1300`, `FILT=4`, `10 Hz` örnekleme (`100` örnek, `10,0 s` sonunda manuel `START` durdurma → `INFO,STOPPED_AT_STEP=3,PEAK=8`).  
Excel raporu: [MKT308_Thrust_Test_Run1.xlsx](MKT308_Thrust_Test_Run1.xlsx).

| PWM (µs) | Örnek (`n`) | Ort. RPM | Maks. RPM | Ort. Sıcaklık (°C) | Sıcaklık Aralığı (°C) | Ort. İtki (`g`) | Maks. İtki (`g`) |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **`1000`** | `29` | `0,0` | `0` | `27,00` | `27–27` | `0,00` | `0` |
| **`1100`** | `30` | `13,5` | `14` | `27,23` | `26–29` | `0,00` | `0` |
| **`1200`** | `30` | `4.525,0` | `4.971` | `28,27` | `27–29` | `2,03` | `3` |
| **`1300`** | `11` | `7.265,8` | `7.885` | `28,82` | `28–29` | `5,73` | `8` |

*(Önceki elle baskı testinde — [live_test_run.csv](live_test_run.csv), `229` satır, `22,9 s` — `HX711` boşta `0–2 g`, elle baskıda **`2.260 g`** tepe değerini yakaladı ve `DONE` ile tamamlandı.)*

---

## 5. Multimetre Besleme ve Sinyal Ölçümleri (Gerçek Donanım)

| Ölçüm Noktası | Ölçülen Değer | Not |
| :--- | :---: | :--- |
| `PIC` Pin `11 (VDD)` – Pin `12 (VSS)` | **`5,16 V`** | Doğrudan CP2102 5 V (`1N5819` diyotsuz) |
| `PIC` Pin `32 (VDD)` – Pin `31 (VSS)` | **`5,16 V`** | Çift besleme dengeli |
| `PIC` Pin `1 (MCLR)` – GND *(boşta)* | **`5,14 V`** | `10 kΩ` pull-up aktif |
| `PIC` Pin `6 (RA4)` – GND *(DC kademesi)* | **`1,8 V`** | `500 Hz` kare dalga varlığını doğrular |
| `PIC` Pin `21 (RD2)` – GND | **`4,91 V`** | LCD arka ışık kontrolü aktif |
| `PIC` Pin `13 (OSC1)` / Pin `14 (OSC2)` | `~1,0 V` | 10 MΩ DC prob yüklemesiyle |
| `IDLE` çalışma akımı *(tüm devre)* | **`35 mA`** *(`0,035 A`, multimetre `10 A` kademesi)* | **`~181 mW`** @ `5,16 V` (PIC + LCD + arka ışık + 74HC125 + HX711) |
| `SLEEP` modu akımı *(tüm devre)* | **`9 mA`** *(`0,009 A`, multimetre `10 A` kademesi)* | **`~46 mW`** @ `5,16 V` (**%74,3 tasarruf**, `3,89×` düşüş — C5) |

---

## 6. Fonksiyon ve Sağlamlık Test Matrisi (İster C1–C6, D1–D3, Bölüm 8.1)

| Test / Senaryo | Girdi / Müdahale | Gözlenen Sonuç | Durum |
| :--- | :--- | :--- | :---: |
| Kimlik & Durum CLI | `*IDN?`, `STATUS` | `KOU-MKT308,PIC16F887-THRUST-STAND-LCD,v2.1` · `ST=2,FLT=0,...` | ✅ |
| Geçersiz kutup sayısı | `POLES 15` (tek sayı) | `ERR,OUT_OF_RANGE(EVEN 2..36)` | ✅ |
| Geçersiz filtre penceresi | `FILTER 3` | `ERR,INVALID(USE 1,4,8)` | ✅ |
| Tanımsız komut | `BADCMD` | `ERR,UNKNOWN_CMD` | ✅ |
| Geçerli ayar & EEPROM kayıt | `POLES 14`, `FILTER 4`, `SCALE 438`, `SAVE` | `OK,SAVED` (reset/enerji sonrası korundu) | ✅ |
| Dara (`HX711`, 8 örnek) | `TARE` | `OK,TARE` → `INFO,READY,...` | ✅ |
| `E-02` telemetri kayıp koruması | 3D modda / telemetrisiz `PWM > 1000 µs` | `0,5 s` içinde `FAULT,E-02`, motor durdu | ✅ |
| `RESET` bug düzeltme testi | `RESET` (+900 ms bekleme) | `OK,FAULT_CLEARED`, sahte `E-01` **yok**, `ST=2,FLT=0` | ✅ |
| Otomatik `SLEEP` & `RB4` uyanma | 60 sn boşta → `START` bas | Ekran kapandı → basınca anında uyandı *(yeni kodda `ST_RUN`'a atlamaz)* | ✅ |
| Manuel acil durdurma | `RUN` sırasında `START` bas | `DONE` · `INFO,STOPPED_AT_STEP=3,PEAK=8` | ✅ |
| Enerji kesme–geri verme (`C1`) | Demo öncesi prova | EEPROM'dan `STEP` ve ayarlar geri yüklenir | ⏳ Prova |
| EEPROM imza bozma (`C2`) | İlk açılışta `EE=FACTORY` | Fabrika ayarlarına dönüş | ✅ *(ilk açılış)* |

---

## 7. Teslim Öncesi Kalan Ölçüm Görevleri
- [x] Proteus `OSCILLOSCOPE`'ta `10 µs/div` + `Cursors` ile `RA5` darbe genişliği **`38,75 µs` (%3,88 CPU)** olarak ölçüldü ve kaydedildi.
- [ ] Mümkünse laboratuvarda gerçek osiloskop ile `RA4` ve `RA5` ekran görüntüsünü al (`B1`, `B4`).
- [x] `FILTER 1`, `4`, `8` yüksüz gürültü ve teorik gecikme karşılaştırma ölçümü yapıldı (`675` örnek). *(İsteğe bağlı: sabit ağırlık / motor titreşimi altında da tekrarlanabilir.)*
- [x] Multimetreyle `IDLE` (`35 mA`) ve `SLEEP` (`9 mA`) akımı ölçüldü (`C5` — **%74,3 tasarruf**).
- [ ] Sağlam `LCD 1602A` takıp fotoğraf/video çek.

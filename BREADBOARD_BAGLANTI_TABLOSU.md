# MKT-308 — Breadboard Bağlantı Tablosu
**PIC16F887 BLDC İtki Test Düzeneği (Gerçek Donanım Kurulumu)**

Bu tablo, [pic16f887_thrust_stand_lcd.c](pic16f887_thrust_stand_lcd.c) yazılımındaki pin atamalarıyla birebir uyumludur. Proteus'taki `74HCT257` yerine gerçek kurulumda **`74HC125N` (DIP-14)** doğrudan kullanılır (`BSS138` yok, kod değişikliği gerekmez).

> [!CAUTION]
> ESC'nin kırmızı **+5 V BEC** kablosu breadboard'a **bağlanmaz**. Motor/ESC yalnızca 4S LiPo'dan beslenir. Breadboard'a ESC'den yalnızca **PWM sinyali**, **telemetri (`T`)** ve **ortak GND** girer.

---

## 1. Güç Hatları (Breadboard Rayları)

| Kaynak | Hedef | Not |
| :--- | :--- | :--- |
| CP2102 `5V` | Breadboard **+ rayı** (kırmızı) | Tüm devrenin tek +5 V kaynağı |
| CP2102 `GND` | Breadboard **– rayı** (mavi) | Ortak toprak |
| `100 µF 16 V` elektrolitik | `+` bacak → + ray, `–` bacak → – ray | Ana besleme filtresi (CP2102'ye yakın) |
| Üst + alt raylar | Kısa jumper ile birleştir | **830'luk breadboard'larda raylar ortada bölünmüş olabilir** — her iki yarıyı da köprüle |

> [!TIP]
> Sleep akımını ölçmek için CP2102 `5V` ile + ray arasına 2-pin header + jumper şapka koyabilirsin; ölçümde şapkayı çıkarıp yerine ampermetre bağlanır. `1N5819` bu kurulumda **zorunlu değil** (K150 çipi ZIF soketinde programladığı için breadboard'a programlayıcı bağlanmaz). Diyot seri kullanılırsa besleme ~4,6 V'a düşer; BOR eşiği 4,0 V olduğu için çalışır ama zorunlu değilse kullanma.

---

## 2. PIC16F887 (DIP-40) — Pin Pin Bağlantı Tablosu

Çipi breadboard'un orta kanalına oturt (çentik/Pin 1 sola bakacak şekilde).

| Pin | PIC Pini | Bağlanacağı Yer | Ek Eleman |
| :---: | :--- | :--- | :--- |
| **1** | `RE3/MCLR` | `10 kΩ` → +5 V **ve** RESET butonu → GND | `10 kΩ` pull-up |
| **2** | `RA0` | MODE butonu → GND | `10 kΩ` → +5 V |
| **3** | `RA1` | UP butonu → GND | `10 kΩ` → +5 V |
| **4** | `RA2` | DOWN butonu → GND | `10 kΩ` → +5 V |
| **5** | `RA3` | `330 Ω` → **Kırmızı LED** anot; katot → GND | `LED_FAULT` |
| **6** | `RA4` | **Osiloskop test noktası** (500 Hz kare dalga) | Boş bırakılabilir |
| **7** | `RA5` | **Osiloskop test noktası** (Timer2 ISR süresi) | Boş bırakılabilir |
| **8** | `RE0` | `330 Ω` → **Yeşil LED** anot; katot → GND | `LED_RUN` |
| 9, 10 | `RE1`, `RE2` | **Boş** | Yazılım çıkış yapar |
| **11** | `VDD` | **+5 V** | `100 nF` → Pin 12 (çipe en yakın) |
| **12** | `VSS` | **GND** | — |
| **13** | `OSC1` | **20 MHz kristal** bacak 1 + `22 pF` → GND | Bacaklar kısa olsun |
| **14** | `OSC2` | **20 MHz kristal** bacak 2 + `22 pF` → GND | Bacaklar kısa olsun |
| **15** | `RC0` | HX711 **`DT` (DOUT)** | `10 kΩ` → +5 V (kopukluk = `E-01` algısı için) |
| **16** | `RC1` | HX711 **`SCK`** | — |
| **17** | `RC2/CCP1` | **ESC sinyal kablosu** (beyaz/sarı) | 50 Hz, 1000–2000 µs |
| **18** | `RC3` | 74HC125 **Pin 1 (`1OE`)** | ESC kanal seçimi (LOW = aktif) |
| 19 | `RD0` | LCD **Pin 4 (`RS`)** | — |
| 20 | `RD1` | LCD **Pin 6 (`E`)** | — |
| **21** | `RD2` | `1 kΩ` → **BC547/BC548 Baz** | LCD arka ışık kontrolü |
| 22 | `RD3` | **Boş** | — |
| **23** | `RC4` | 74HC125 **Pin 4 (`2OE`)** | PC kanal seçimi (LOW = aktif) |
| 24 | `RC5` | **Boş** | — |
| **25** | `RC6/TX` | CP2102 **`RXD`** | PIC → PC (CSV / CLI yanıtı) |
| **26** | `RC7/RX` | 74HC125 **Pin 3 (`1Y`) + Pin 6 (`2Y`)** birleşik | `10 kΩ` → +5 V |
| 27 | `RD4` | LCD **Pin 11 (`D4`)** | — |
| 28 | `RD5` | LCD **Pin 12 (`D5`)** | — |
| 29 | `RD6` | LCD **Pin 13 (`D6`)** | — |
| 30 | `RD7` | LCD **Pin 14 (`D7`)** | — |
| **31** | `VSS` | **GND** | — |
| **32** | `VDD` | **+5 V** | `100 nF` → Pin 31 (çipe en yakın) |
| 33–36 | `RB0`–`RB3` | **Boş** | Yazılım çıkış LOW yapar |
| **37** | `RB4` | START/WAKE butonu → GND | Dahili pull-up açık (istersen `10 kΩ` → +5 V ekle) |
| 38 | `RB5` | **Boş** | — |
| 39, 40 | `RB6`, `RB7` | **Boş** | K150 ZIF'te programlandığı için kullanılmaz |

> [!IMPORTANT]
> **Her iki besleme çifti de bağlanmalı:** Pin 11–12 **ve** Pin 32–31. Sadece birini bağlamak çipin kararsız çalışmasına neden olur.

---

## 3. 16×2 LCD (HD44780, Paralel, I2C'siz)

| LCD Pin | İsim | Bağlantı |
| :---: | :--- | :--- |
| 1 | `VSS` | GND |
| 2 | `VDD` | +5 V |
| 3 | `V0` (Kontrast) | **10 kΩ trimpot orta bacağı**; trimpotun diğer iki bacağı +5 V ve GND |
| 4 | `RS` | PIC Pin 19 (`RD0`) |
| 5 | `RW` | **GND** (sadece yazma) |
| 6 | `E` | PIC Pin 20 (`RD1`) |
| 7–10 | `D0`–`D3` | **Boş** (4-bit modda kullanılmaz) |
| 11 | `D4` | PIC Pin 27 (`RD4`) |
| 12 | `D5` | PIC Pin 28 (`RD5`) |
| 13 | `D6` | PIC Pin 29 (`RD6`) |
| 14 | `D7` | PIC Pin 30 (`RD7`) |
| 15 | `A` (Arka ışık +) | **`330 Ω` → +5 V** (daha parlak istersen 2× `330 Ω` paralel ≈ 165 Ω) |
| 16 | `K` (Arka ışık –) | **BC547/BC548 Kolektör** |

**Arka Işık Transistörü (BC547 / BC548, TO-92):**

| Transistör Bacağı | Bağlantı |
| :--- | :--- |
| **Baz (B)** | `1 kΩ` → PIC Pin 21 (`RD2`) |
| **Kolektör (C)** | LCD Pin 16 (`K`) |
| **Emiter (E)** | GND |

> [!NOTE]
> BC547/BC548 düz yüzü sana bakarken bacak sırası genelde **C – B – E**'dir; üreticiye göre değişebilir, datasheet'ten kontrol et. Ekran ilk açılışta boş görünürse önce **trimpotu çevir**; çoğu zaman sorun kontrasttır.

---

## 4. `74HC125N` (DIP-14) — 2:1 UART RX Çoklayıcı *(BSS138'siz)*

`OE` girişleri **aktif-LOW**'dur: `RC3=0` → ESC telemetrisi RX'e gider (`RUN` modu); `RC4=0` → PC komutları RX'e gider (`IDLE`/`FAULT` modu). Yazılım ikisini asla aynı anda açmaz.

| 74HC125 Pin | İsim | Bağlantı |
| :---: | :--- | :--- |
| 1 | `1OE` | PIC Pin 18 (`RC3`) |
| 2 | `1A` | **ESC `T` pad'i** *(Aocoda RC 70A, doğrudan)* |
| 3 | `1Y` | PIC Pin 26 (`RC7`) — Pin 6 ile birleşik |
| 4 | `2OE` | PIC Pin 23 (`RC4`) |
| 5 | `2A` | **CP2102 `TXD`** *(doğrudan)* |
| 6 | `2Y` | PIC Pin 26 (`RC7`) — Pin 3 ile birleşik |
| 7 | `GND` | GND |
| 8 | `3Y` | Boş |
| 9 | `3A` | **GND** |
| 10 | `3OE` | **+5 V** (kanal kapalı) |
| 11 | `4Y` | Boş |
| 12 | `4A` | **GND** |
| 13 | `4OE` | **+5 V** (kanal kapalı) |
| 14 | `VCC` | +5 V + `100 nF` → Pin 7 |

> [!WARNING]
> **`74HC125` 3,3 V Eşik Notu:** `74HC125` 5 V'ta kesin HIGH eşiği `V_IH = 3,5 V`'tur; CP2102 ve ESC'nin `3,3 V` sinyalleri teoride sınırın hemen altındadır. Devreye zarar vermez ve çoğu çip masaüstünde çalışır; ancak komut yanıtsızlığı veya motor çalışırken **`E-02`** görürsen kabloları kısalt, sorun sürerse **`74HCT125N`** tak (pinleri birebir aynıdır, sadece sök-tak yapılır).

---

## 5. HX711 Modülü + 5 kg Load Cell

| HX711 Pin | Bağlantı |
| :--- | :--- |
| `VCC` | +5 V (+ `100 nF` → GND, modüle yakın) |
| `GND` | GND |
| `DT` (DOUT) | PIC Pin 15 (`RC0`) |
| `SCK` | PIC Pin 16 (`RC1`) |

| Load Cell Kablosu (tipik renk) | HX711 Girişi |
| :--- | :--- |
| Kırmızı | `E+` |
| Siyah | `E–` |
| Beyaz | `A–` |
| Yeşil | `A+` |

> [!TIP]
> Load cell'e bastığında LCD'de `L:` değeri **artmıyor, 0'da kalıyorsa** `A+` ve `A–` kablolarının yerini değiştir (yazılım negatif yönü 0 olarak gösterir). Kalibrasyon için bilinen bir ağırlık koyup seri terminalden `SCALE <değer>` komutuyla ayarla (varsayılan `420`).

---

## 6. CP2102 USB-TTL Modülü

| CP2102 Pin | Bağlantı |
| :--- | :--- |
| `5V` | Breadboard + rayı |
| `GND` | Breadboard – rayı |
| `TXD` | `74HC125` **Pin 5 (`2A`)** — *doğrudan PIC'e değil!* |
| `RXD` | PIC Pin 25 (`RC6/TX`) |
| `3V3`, `DTR`, `RST` | **Boş** |

Seri terminal ayarı: **115200 baud, 8N1**, satır sonu **CR veya CR+LF**.

---

## 7. ESC (Aocoda RC 70A) ve Motor (Ayrı Güç Hattı)

| ESC Kablosu | Bağlantı |
| :--- | :--- |
| Sinyal (beyaz/sarı/turuncu) | PIC Pin 17 (`RC2`) |
| GND (siyah/kahverengi) | Breadboard GND (**tek noktadan**) |
| +5 V BEC (kırmızı) | **BAĞLAMA** — bant ile yalıt |
| Telemetri `T` pad | **`74HC125` Pin 2 (`1A`)** |
| Güç kabloları (kalın) | 4S LiPo (XT60) |
| Motor fazları (3 kablo) | A2212 motor |

> [!WARNING]
> **A2212 2450KV + 4S** kombinasyonu çok yüksek devir üretir. İlk testi **pervanesiz** yap, ardından küçük pervaneyle ve seri terminalden `MAXPWM 1300` gibi düşük bir tavanla başla. A2212 14 kutupludur; yazılımdaki varsayılan `POLES 14` doğrudur.

---

## 8. Butonlar ve LED'ler — Özet

| Eleman | Bir Ucu | Diğer Ucu | Ek |
| :--- | :--- | :--- | :--- |
| RESET butonu | PIC Pin 1 | GND | Pin 1'de `10 kΩ` pull-up |
| MODE butonu | PIC Pin 2 | GND | `10 kΩ` pull-up |
| UP butonu | PIC Pin 3 | GND | `10 kΩ` pull-up |
| DOWN butonu | PIC Pin 4 | GND | `10 kΩ` pull-up |
| START/WAKE butonu | PIC Pin 37 | GND | Dahili pull-up |
| Kırmızı LED (`FAULT`) | `330 Ω` ← PIC Pin 5 | Katot → GND | Uzun bacak = anot |
| Yeşil LED (`RUN`) | `330 Ω` ← PIC Pin 8 | Katot → GND | Uzun bacak = anot |

> [!NOTE]
> 4 bacaklı 6×6 tact butonlarda karşılıklı bacak çiftleri içeriden zaten bağlıdır. Butonu breadboard'un orta kanalına oturtup **çapraz** bacakları kullanırsan yanlış bağlantı riski olmaz.

---

## 9. Malzeme Sayım Kontrolü

| Eleman | Gereken | Kullanım Yeri |
| :--- | :---: | :--- |
| `10 kΩ` | 6 (+1 opsiyonel) | MCLR, RA0, RA1, RA2, RC7, RC0 (+RB4) |
| `1 kΩ` | 1 | BC547/BC548 baz |
| `330 Ω` | 3 (+1 opsiyonel) | 2× LED, LCD arka ışık |
| `22 pF` | 2 | Kristal |
| `100 nF` | 4 | PIC ×2, 74HC125, HX711 |
| `100 µF` | 1 | Ana besleme |
| `74HC125N` | 1 | 2:1 UART RX çoklayıcı (DIP-14) |
| Tact buton | 5 | RESET, MODE, UP, DOWN, START |
| 10 kΩ trimpot | 1 | LCD kontrast |

---

## 10. Kurulum Sırası ve İlk Açılış Testi

1. **Programla:** PIC16F887'yi K150 ZIF soketine tak, [pic16f887_thrust_stand_lcd.hex](pic16f887_thrust_stand_lcd.hex) dosyasını yaz (Fuses: `HS`, `WDT=ON`, `PWRT=ON`, `MCLR=ON`, `BOR=ON`, **`LVP=OFF`**). Sonra breadboard'a tak.
2. **Güç + PIC çekirdeği:** Raylar, Pin 11/12/31/32, iki `100 nF`, kristal + `22 pF`, MCLR `10 kΩ`.
3. **LCD + trimpot + arka ışık transistörü.**
4. **Butonlar + LED'ler.**
5. **HX711 + load cell.**
6. **`74HC125` + CP2102.**
7. **İlk açılış (motor/ESC bağlı DEĞİLKEN):** USB'yi tak. Beklenen:
   - LCD: `POST: KONTROL` → `DARA ALINIYOR...` → `PK:   0g L:   0g` / `P:14 F:4 [HAZIR]`
   - Seri terminal: `POST,START,EE=FACTORY,...` → `POST,PASS` → `INFO,READY,PEAK=0,STEP=0`
   - `*IDN?` yazıp Enter → `KOU-MKT308,PIC16F887-THRUST-STAND-LCD,v2.1`
8. **ESC bağla (pervanesiz):** sinyal + GND + `T` pad (`74HC125` Pin 2 / `1A`). `START` komutu ver; LCD'de PWM, RPM ve sıcaklık değerlerinin aktığını gör.

### Sorun Giderme

| Belirti | Olası Neden |
| :--- | :--- |
| LCD'de sadece dolu kutucuklar veya hiçbir şey yok | Kontrast trimpotu ayarsız; ya da kristal/besleme hatası (PIC çalışmıyor) |
| LCD boş, seri terminalde de hiçbir şey yok | Pin 32/31 bağlı değil, kristal çalışmıyor veya MCLR LOW'da kalmış |
| Terminal çıktı var ama komutlara cevap yok | CP2102 `TXD` doğrudan PIC'e bağlanmış; `74HC125` Pin 4/23 bağlantısı eksik; veya `3,3 V` eşiği sınırda (`74HCT125N` dene) |
| Açılışta `FAULT,E-01` | HX711 `DT`/`SCK` bağlantısı veya beslemesi hatalı |
| Testte `FAULT,E-02` | ESC `T` pad bağlı değil, `74HC125` Pin 1/2 bağlantısı eksik veya `3,3 V` eşiği sınırda (`74HCT125N` dene) |
| Ağırlık hep 0 | Load cell `A+`/`A–` ters |

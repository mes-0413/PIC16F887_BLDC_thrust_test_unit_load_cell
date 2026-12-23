#!/usr/bin/env python3
"""
MKT-308 PIC16F887 BLDC Thrust Stand - 10 Hz CSV & Excel Telemetry Logger
Compatible with Proteus 8 COMPIM / Virtual COM Port & real USB-TTL hardware.

Stream Protocol (115200 8N1):
  Header : Time_s,PWM_us,RPM,Temp_C,Thrust_g,Peak_Thrust_g
  Rows   : 0.1,1000,0,32,0,0 ...
  End    : DONE  (or FAULT,E-xx)

Usage:
  1) Live Serial / Virtual COM Port (e.g. com0com with Proteus COMPIM):
       python log_thrust_to_excel.py --port COM3 --start
  2) Convert text copied from Proteus Virtual Terminal:
       python log_thrust_to_excel.py --from-log vterm_capture.txt
  3) Generate sample demo CSV/XLSX report:
       python log_thrust_to_excel.py --demo
"""

import argparse
import csv
import datetime as dt
import os
import re
import sys

EXPECTED_HEADER = ["Time_s", "PWM_us", "RPM", "Temp_C", "Thrust_g", "Peak_Thrust_g"]


def parse_csv_rows_from_lines(lines):
    rows = []
    in_table = False
    status_note = "DONE"
    for raw in lines:
        line = raw.strip()
        if not line:
            continue
        if line.startswith("Time_s,PWM_us,RPM"):
            in_table = True
            continue
        if line == "DONE":
            status_note = "DONE"
            if rows:
                break
            continue
        if line.startswith("FAULT,"):
            status_note = line
            if rows:
                break
            continue
        if in_table or (line[0].isdigit() and line.count(",") == 5):
            parts = [p.replace("\x00", " ").strip() for p in line.split(",")]
            if len(parts) == 6:
                parts[0] = re.sub(r"\s+", ".", parts[0])
                try:
                    row = [
                        float(parts[0]),
                        int(parts[1]),
                        int(parts[2]),
                        int(parts[3]),
                        int(parts[4]),
                        int(parts[5]),
                    ]
                    rows.append(row)
                except ValueError:
                    pass
    return rows, status_note


def generate_demo_rows():
    rows = []
    steps = [
        (1000, 30),
        (1100, 30),
        (1200, 30),
        (1300, 30),
        (1400, 30),
        (1500, 30),
        (1600, 30),
        (1000, 20),
    ]
    t_idx = 0
    peak = 0
    for pwm, count in steps:
        for _ in range(count):
            t_idx += 1
            t_s = round(t_idx * 0.1, 1)
            rpm = 0 if pwm <= 1000 else (pwm - 1000) * 13
            temp = 32 + ((pwm - 1000) // 25 if pwm > 1000 else 0)
            thrust = 0 if pwm <= 1000 else int(((pwm - 1000) / 600.0) ** 1.75 * 1850)
            if thrust > peak:
                peak = thrust
            rows.append([t_s, pwm, rpm, temp, thrust, peak])
    return rows


def save_outputs(rows, out_stem, status_note="DONE"):
    csv_path = f"{out_stem}.csv"
    with open(csv_path, "w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        writer.writerow(EXPECTED_HEADER)
        writer.writerows(rows)
    print(f"[OK] CSV kaydedildi: {csv_path} ({len(rows)} satir, durum={status_note})")

    try:
        import openpyxl
        from openpyxl.chart import LineChart, Reference
        from openpyxl.styles import Alignment, Border, Font, PatternFill, Side
        from openpyxl.utils import get_column_letter
        from openpyxl.worksheet.table import Table, TableStyleInfo
    except ImportError:
        print("[BILGI] openpyxl kurulu degil; yalnizca CSV olusturuldu. (pip install openpyxl)")
        return csv_path, None

    wb = openpyxl.Workbook()

    # -------- Sheet 1: Test_Verileri (Excel Tablosu) --------
    ws_data = wb.active
    ws_data.title = "Test_Verileri"
    ws_data.append(EXPECTED_HEADER)
    for r in rows:
        ws_data.append(r)

    header_fill = PatternFill("solid", fgColor="1F4E78")
    header_font = Font(name="Calibri", size=11, bold=True, color="FFFFFF")
    center = Alignment(horizontal="center", vertical="center")
    thin = Side(border_style="thin", color="BFBFBF")
    border = Border(left=thin, right=thin, top=thin, bottom=thin)

    for col in range(1, 7):
        cell = ws_data.cell(row=1, column=col)
        cell.fill = header_fill
        cell.font = header_font
        cell.alignment = center

    num_formats = {1: "0.0", 2: "0", 3: "#,##0", 4: "0", 5: "#,##0", 6: "#,##0"}
    last_row = len(rows) + 1
    for r_idx in range(2, last_row + 1):
        for c_idx in range(1, 7):
            cell = ws_data.cell(row=r_idx, column=c_idx)
            cell.number_format = num_formats[c_idx]
            cell.alignment = center

    for c_idx, width in {1: 11, 2: 11, 3: 11, 4: 10, 5: 12, 6: 16}.items():
        ws_data.column_dimensions[get_column_letter(c_idx)].width = width
    ws_data.row_dimensions[1].height = 24
    ws_data.freeze_panes = "A2"

    tbl = Table(displayName="ThrustData", ref=f"A1:F{last_row}")
    tbl.tableStyleInfo = TableStyleInfo(
        name="TableStyleMedium9",
        showFirstColumn=False,
        showLastColumn=False,
        showRowStripes=True,
        showColumnStripes=False,
    )
    ws_data.add_table(tbl)

    # -------- Sheet 2: Ozet_ve_Grafikler --------
    ws = wb.create_sheet(title="Ozet_ve_Grafikler", index=0)
    ws.views.sheetView[0].showGridLines = False

    ws.merge_cells("A1:P1")
    title = ws["A1"]
    title.value = f"KOU MKT-308 — PIC16F887 BLDC İtki Test Raporu ({os.path.basename(csv_path)})"
    title.font = Font(name="Calibri", size=15, bold=True, color="FFFFFF")
    title.fill = header_fill
    title.alignment = center
    ws.row_dimensions[1].height = 30

    ws.merge_cells("A2:P2")
    sub = ws["A2"]
    sub.value = (
        f"Kayıt: {dt.datetime.now().strftime('%Y-%m-%d %H:%M:%S')} | "
        f"Durum: {status_note} | Protokol: 115200 8N1 (10 Hz)"
    )
    sub.font = Font(name="Calibri", size=10, italic=True, color="1F4E78")
    sub.fill = PatternFill("solid", fgColor="D9E1F2")
    sub.alignment = center
    ws.row_dimensions[2].height = 20

    kpis = [
        ("Toplam Örnek Sayısı", f"=COUNTA(Test_Verileri!A2:A{last_row})", "0"),
        ("Test Süresi (s)", f"=MAX(Test_Verileri!A2:A{last_row})", "0.0"),
        ("Maks. RPM", f"=MAX(Test_Verileri!C2:C{last_row})", "#,##0"),
        ("Maks. İtki (g)", f"=MAX(Test_Verileri!E2:E{last_row})", "#,##0"),
        ("Peak Thrust (g)", f"=MAX(Test_Verileri!F2:F{last_row})", "#,##0"),
        ("Maks. ESC Sıcaklığı (°C)", f"=MAX(Test_Verileri!D2:D{last_row})", "0"),
    ]

    ws.merge_cells("A4:C4")
    ws["A4"].value = "Özet Metrik"
    ws["A4"].font = header_font
    ws["A4"].fill = header_fill
    ws["A4"].alignment = center
    ws["D4"].value = "Değer"
    ws["D4"].font = header_font
    ws["D4"].fill = header_fill
    ws["D4"].alignment = center

    for i, (label, formula, fmt) in enumerate(kpis, start=5):
        ws.merge_cells(f"A{i}:C{i}")
        lbl = ws[f"A{i}"]
        lbl.value = label
        lbl.font = Font(name="Calibri", size=11, bold=True)
        lbl.fill = PatternFill("solid", fgColor="F2F2F2")
        lbl.alignment = Alignment(horizontal="left", vertical="center")
        for col in range(1, 4):
            ws.cell(row=i, column=col).border = border
        val = ws[f"D{i}"]
        val.value = formula
        val.number_format = fmt
        val.font = Font(name="Calibri", size=11, bold=True, color="1F4E78")
        val.alignment = center
        val.border = border

    step_headers = ["PWM (µs)", "Ort. RPM", "Ort. Sıcaklık (°C)", "Ort. İtki (g)"]
    for idx, text in enumerate(step_headers, start=6):
        c = ws.cell(row=4, column=idx, value=text)
        c.font = header_font
        c.fill = header_fill
        c.alignment = center
        c.border = border

    pwm_levels = sorted({r[1] for r in rows})
    for s_idx, pwm_val in enumerate(pwm_levels, start=5):
        c_pwm = ws.cell(row=s_idx, column=6, value=pwm_val)
        c_pwm.font = Font(name="Calibri", size=11, bold=True)
        c_pwm.fill = PatternFill("solid", fgColor="F2F2F2")
        c_pwm.alignment = center
        c_pwm.border = border

        c_rpm = ws.cell(row=s_idx, column=7, value=f"=AVERAGEIF(Test_Verileri!B2:B{last_row},F{s_idx},Test_Verileri!C2:C{last_row})")
        c_rpm.number_format = "#,##0"
        c_rpm.alignment = center
        c_rpm.border = border

        c_tmp = ws.cell(row=s_idx, column=8, value=f"=AVERAGEIF(Test_Verileri!B2:B{last_row},F{s_idx},Test_Verileri!D2:D{last_row})")
        c_tmp.number_format = "0.0"
        c_tmp.alignment = center
        c_tmp.border = border

        c_thr = ws.cell(row=s_idx, column=9, value=f"=AVERAGEIF(Test_Verileri!B2:B{last_row},F{s_idx},Test_Verileri!E2:E{last_row})")
        c_thr.number_format = "0.0"
        c_thr.alignment = center
        c_thr.border = border

    for col, w in [("A", 12), ("B", 12), ("C", 12), ("D", 13), ("E", 4), ("F", 13), ("G", 13), ("H", 18), ("I", 14)]:
        ws.column_dimensions[col].width = w

    chart_start_row = max(12, 6 + len(pwm_levels) + 1)
    if len(rows) >= 2:
        cats_ref = Reference(ws_data, min_col=1, min_row=2, max_row=last_row)

        def add_chart(title_text, y_title, col_indices, colors, anchor):
            ch = LineChart()
            ch.title = title_text
            ch.style = 10
            ch.y_axis.title = y_title
            ch.x_axis.title = "Zaman (s)"
            ch.width = 17.5
            ch.height = 9.0
            ch.legend.position = "b"
            for col_i, hex_color in zip(col_indices, colors):
                data_ref = Reference(ws_data, min_col=col_i, min_row=1, max_row=last_row)
                ch.add_data(data_ref, titles_from_data=True)
                series = ch.series[-1]
                series.graphicalProperties.line.solidFill = hex_color
                series.graphicalProperties.line.width = 24000
            ch.set_categories(cats_ref)
            ch.x_axis.tickLblSkip = max(1, len(rows) // 10)
            ws.add_chart(ch, anchor)

        add_chart("İtki (g) ve Peak Thrust (g) vs Zaman", "İtki (g)", [5, 6], ["1F77B4", "D62728"], f"A{chart_start_row}")
        add_chart("Motor Devri (RPM) vs Zaman", "RPM", [3], ["2CA02C"], f"I{chart_start_row}")
        add_chart("PWM Sinyali (µs) vs Zaman", "PWM (µs)", [2], ["FF7F0E"], f"A{chart_start_row + 18}")
        add_chart("ESC Sıcaklığı (°C) vs Zaman", "Sıcaklık (°C)", [4], ["9467BD"], f"I{chart_start_row + 18}")

    xlsx_path = f"{out_stem}.xlsx"
    wb.save(xlsx_path)
    print(f"[OK] Excel raporu kaydedildi: {xlsx_path}")
    return csv_path, xlsx_path


def capture_from_serial(port, baud, send_start, timeout_s):
    try:
        import serial
    except ImportError:
        print("[HATA] pyserial kurulu degil! Kurulum: pip install pyserial", file=sys.stderr)
        sys.exit(1)

    print(f"[BAGLANTI] {port} @ {baud} 8N1 aciliyor...")
    captured = []
    with serial.Serial(port, baudrate=baud, timeout=1.0) as ser:
        if send_start:
            ser.write(b"START\r")
            print("[TX] START komutu gonderildi.")
        t0 = dt.datetime.now()
        while (dt.datetime.now() - t0).total_seconds() < timeout_s:
            raw = ser.readline()
            if not raw:
                continue
            line = raw.decode("latin1", errors="replace").strip()
            if not line:
                continue
            print(f"  {line}")
            captured.append(line)
            if line == "DONE" or line.startswith("FAULT,"):
                break
    return parse_csv_rows_from_lines(captured)


def main():
    ap = argparse.ArgumentParser(description="MKT-308 PIC16F887 BLDC Thrust Stand CSV/Excel Logger")
    ap.add_argument("--port", help="Seri port adi (orn: COM3)")
    ap.add_argument("--baud", type=int, default=115200, help="Baud hizi (varsayilan: 115200)")
    ap.add_argument("--start", action="store_true", help="Baglaninca otomatik START komutu gonder")
    ap.add_argument("--timeout", type=int, default=45, help="Maksimum kayit suresi (saniye)")
    ap.add_argument("--from-log", help="Proteus Virtual Terminal metin dosyasindan disa aktar")
    ap.add_argument("--demo", action="store_true", help="Ornek test verisiyle CSV/XLSX uret")
    ap.add_argument("--out", help="Cikti dosya koku (uzantisiz)")
    args = ap.parse_args()

    stamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S")
    out_stem = args.out or os.path.join(os.path.dirname(os.path.abspath(__file__)), f"thrust_run_{stamp}")

    if args.demo:
        rows = generate_demo_rows()
        save_outputs(rows, out_stem, "DEMO")
    elif args.from_log:
        with open(args.from_log, "r", encoding="utf-8", errors="replace") as f:
            rows, note = parse_csv_rows_from_lines(f.readlines())
        if not rows:
            print("[HATA] Dosyada gecerli CSV telemetri satiri bulunamadi.", file=sys.stderr)
            sys.exit(1)
        save_outputs(rows, out_stem, note)
    elif args.port:
        rows, note = capture_from_serial(args.port, args.baud, args.start, args.timeout)
        if not rows:
            print("[HATA] Seri porttan CSV verisi alinamadi.", file=sys.stderr)
            sys.exit(1)
        save_outputs(rows, out_stem, note)
    else:
        ap.print_help()


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Generate res/Tornado.svg (mm units, Distortion pattern) FROM the final
widget coordinates parsed out of src/Tornado.cpp, so artwork can never
drift from the code. Panel: 1000 px wide x 380 px high -> mm at
128.5mm/380px (standard 3U height)."""
import pathlib
import re
import xml.sax.saxutils as sax

ROOT = pathlib.Path(__file__).resolve().parent.parent
CPP = ROOT / "src" / "Tornado.cpp"
OUT = ROOT / "res" / "Tornado.svg"

LABELS = {
    "TOPOLOGY_PARAM": "Filter Routing",
    "INPUT_ROUTING_PARAM": "Input Routing",
    "NOISE_LEVEL_PARAM": "Noise",
    "F1_SHAPE_PARAM": "F1 Shape",
    "F1_CUTOFF_PARAM": "F1 Cutoff",
    "F1_Q_PARAM": "F1 Q",
    "F1_RES_PARAM": "F1 Resonance",
    "F1_LFO_RATE_PARAM": "F1 LFO Rate",
    "F1_LFO_WAVE_PARAM": "F1 LFO Wave",
    "F1_LFO_AMT_PARAM": "F1 LFO Amt",
    "F1_ENVFOL_AMT_PARAM": "F1 Env Follow",
    "F2_SHAPE_PARAM": "F2 Shape",
    "F2_CUTOFF_PARAM": "F2 Cutoff",
    "F2_Q_PARAM": "F2 Q",
    "F2_RES_PARAM": "F2 Resonance",
    "F2_LFO_RATE_PARAM": "F2 LFO Rate",
    "F2_LFO_WAVE_PARAM": "F2 LFO Wave",
    "F2_LFO_AMT_PARAM": "F2 LFO Amt",
    "F2_ENVFOL_AMT_PARAM": "F2 Env Follow",
    "FIL_ENV_A_PARAM": "Filter Env Attack",
    "FIL_ENV_D_PARAM": "Filter Env Decay",
    "FIL_ENV_S_PARAM": "Filter Env Sustain",
    "FIL_ENV_R_PARAM": "Filter Env Release",
    "FIL_ENV_AMT_L_PARAM": "Filter Env Amt L",
    "FIL_ENV_AMT_R_PARAM": "Filter Env Amt R",
    "VCA_ENV_A_PARAM": "VCA Env Attack",
    "VCA_ENV_D_PARAM": "VCA Env Decay",
    "VCA_ENV_S_PARAM": "VCA Env Sustain",
    "VCA_ENV_R_PARAM": "VCA Env Release",
    "VCA_GAIN_PARAM": "VCA Gain",
    "FX_ALGORITHM_PARAM": "FX Algorithm",
    "FX_PARAM1_PARAM": "FX Param 1",
    "FX_PARAM2_PARAM": "FX Param 2",
    "FX_PARAM3_PARAM": "FX Param 3",
    "FX_FEEDBACK_PARAM": "FX Feedback",
    "SEQ_RUN_PARAM": "Seq Run",
    "SEQ_RESET_PARAM": "Seq Reset",
    "SEQ_BPM_PARAM": "Seq BPM",
    "SEQ_DIVISION_PARAM": "Seq Division",
    "SEQ_LENGTH_PARAM": "Seq Length",
    "SEQ_RECORD_PARAM": "Seq Record",
    "SEQ_UNDO_PARAM": "Seq Undo",
    "STEP_SELECT_PARAM": "Seq Step",
    "STEP_F1_CUTOFF_PARAM": "Step F1 Cutoff",
    "STEP_F1_Q_PARAM": "Step F1 Q",
    "STEP_F1_RES_PARAM": "Step F1 Res",
    "STEP_F2_CUTOFF_PARAM": "Step F2 Cutoff",
    "STEP_F2_Q_PARAM": "Step F2 Q",
    "STEP_F2_RES_PARAM": "Step F2 Res",
    "CV_SELECT_PARAM": "CV Selector",
    "CV_DEST_PARAM": "CV Destination",
    "CV_AMOUNT_PARAM": "CV Amount",
    "MASTER_VOLUME_PARAM": "Master Volume",
    "IN_LEFT": "Left Input",
    "IN_RIGHT": "Right Input",
    "IN_F1_CV": "Filter 1 CV In",
    "IN_F2_CV": "Filter 2 CV In",
    "IN_GATE": "Gate Input",
    "IN_VCA_CV": "VCA CV Input",
    "IN_CLOCK": "Clock Input",
    "IN_CV1": "CV In 1",
    "IN_CV2": "CV In 2",
    "IN_CV3": "CV In 3",
    "IN_CV4": "CV In 4",
    "IN_CV5": "CV In 5",
    "IN_CV6": "CV In 6",
    "OUT_LEFT": "Left Output",
    "OUT_RIGHT": "Right Output",
    "OUT_CV_L": "CV Out Left",
    "OUT_CV_R": "CV Out Right",
    "STATUS_PARAM": "Seq Status",
}

MM = 128.5 / 380.0
W_PX, H_PX = 1000.0, 380.0


def widget_coords():
    text = CPP.read_text()
    pat = re.compile(
        r"create(?:Param|Input|Output)Centered<[^>]+>\(Vec\(([\d.]+)f?,\s*([\d.]+)f?\),\s*module,\s*Tornado::(\w+)\)"
    )
    return [(float(x), float(y), ident) for x, y, ident in pat.findall(text)]


def main():
    widgets = widget_coords()
    missing = [i for i in LABELS if i not in {w[2] for w in widgets}]
    if missing:
        raise SystemExit(f"labels without widgets: {missing}")
    unlabeled = [w[2] for w in widgets if w[2] not in LABELS]
    if unlabeled:
        raise SystemExit(f"widgets without labels: {unlabeled}")
    w_mm, h_mm = W_PX * MM, H_PX * MM
    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w_mm:.2f}mm" height="{h_mm:.2f}mm" viewBox="0 0 {w_mm:.2f} {h_mm:.2f}">',
        f'<rect width="{w_mm:.2f}" height="{h_mm:.2f}" fill="#1f2630"/>',
        f'<rect x="0.5" y="0.5" width="{w_mm - 1:.2f}" height="{h_mm - 1:.2f}" fill="none" stroke="#4a5560"/>',
        f'<text x="{w_mm / 2:.2f}" y="5.2" font-family="Arial, sans-serif" font-size="3.4" fill="#f0f0f0" text-anchor="middle" font-weight="bold">Tornado Filter Unit</text>',
    ]
    for x_px, y_px, ident in widgets:
        x = x_px * MM
        y = (y_px - 19) * MM
        lines.append(
            f'<text x="{x:.2f}" y="{y:.2f}" font-family="Arial, sans-serif" font-size="1.85" '
            f'fill="#d7dde2" text-anchor="middle">{sax.escape(LABELS[ident])}</text>'
        )
    lines.append("</svg>")
    OUT.write_text("\n".join(lines) + "\n")
    print(f"wrote {OUT} ({len(widgets)} labels, {w_mm:.2f}mm x {h_mm:.2f}mm, panel {W_PX:.0f}px x {H_PX:.0f}px)")


if __name__ == "__main__":
    main()

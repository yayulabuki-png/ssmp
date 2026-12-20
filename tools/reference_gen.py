#!/usr/bin/env python3
"""Run the ORIGINAL Piano-SSM PyTorch models and store golden outputs for the C++ engine tests.

Needs: torch, numpy, scipy, and a checkout of domdal/piano-ssm with S-Edge_PianoSSM populated.
Golden file layout  (<model name>.golden.bin, little endian):
    u32 frames, u32 head, u32 frame_samples
    float32 roll[frames][88]            piano-roll input  (velocity/127, same convention as synth_midi.py)
    float32 out[frames*frame_samples]   raw model output (before audio*std+mean)
"""
import argparse, os, re, struct, sys, json
import numpy as np


def make_roll(frames, seed):
    rng = np.random.default_rng(seed)
    roll = np.zeros((frames, 88), np.float32)
    cur = np.zeros(88, np.float32)
    for f in range(frames):
        if f % 40 == 0:
            cur = np.zeros(88, np.float32)
            for _ in range(int(rng.integers(1, 7))):
                cur[int(rng.integers(10, 70))] = np.float32(0.2 + 0.8 * rng.random())
        roll[f] = cur
    return roll


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--upstream", required=True, help="piano-ssm checkout")
    ap.add_argument("--out", required=True)
    ap.add_argument("--frames", type=int, default=800)
    a = ap.parse_args()
    up = os.path.abspath(a.upstream)
    a.out = os.path.abspath(a.out)  # resolve before chdir
    os.chdir(up)
    sys.path.insert(0, up)
    import types
    import torch
    # upstream src/models/PianoSSM.py imports torchaudio at module level but never uses it for inference
    sys.modules.setdefault("torchaudio", types.ModuleType("torchaudio"))
    import src.s_edge as s_edge
    import src.models.PianoSSM as M

    os.makedirs(a.out, exist_ok=True)
    midi_rate = {16000: 1000, 24000: 1200, 44100: 1764}
    summary = []
    pdir = os.path.join(up, "pretrained_models")
    for fn in sorted(os.listdir(pdir)):
        m = re.match(r"(PianoSSM_(?:S|L|XL)_MH)_maestro_all_(\d+)_model\.pth$", fn)
        if not m:
            continue
        cls = getattr(M, m.group(1))
        sr = int(m.group(2))
        model = cls(sample_rate=sr, midi_rate=midi_rate[sr], activation=torch.nn.Tanh(),
                    model_base=s_edge, n_instruments=10, step_scale=1.0)
        model.load_state_dict(torch.load(os.path.join(pdir, fn), map_location="cpu", weights_only=True))
        model.eval()
        roll = make_roll(a.frames, 4242)
        head = 3
        with torch.no_grad():
            out = model({"midi": torch.from_numpy(roll)[None], "year": torch.tensor([head])})["audio"]
        out = out.squeeze().numpy().astype(np.float32)
        copy = sr // midi_rate[sr]
        assert out.shape == (a.frames * copy,), out.shape
        name = fn[: -len("_model.pth")]
        with open(os.path.join(a.out, name + ".golden.bin"), "wb") as f:
            f.write(struct.pack("<3I", a.frames, head, copy))
            f.write(roll.astype("<f4").tobytes())
            f.write(out.astype("<f4").tobytes())
        rms = float(np.sqrt(np.mean(out.astype(np.float64) ** 2)))
        summary.append({"model": name, "frames": a.frames, "head": head, "samples": int(out.size), "rms": rms})
        print(f"{name:42s} samples={out.size} rms={rms:.4f}")
    with open(os.path.join(a.out, "golden_summary.json"), "w") as f:
        json.dump(summary, f, indent=2)
    print(f"{len(summary)} golden files written (torch {torch.__version__})")


if __name__ == "__main__":
    main()

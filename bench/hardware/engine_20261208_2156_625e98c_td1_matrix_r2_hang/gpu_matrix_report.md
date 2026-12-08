# GPU attribution matrix

Label: ****; build ?; 0 rows.

> Not a HARDWARE run: GPU times below are emulator/host artefacts, use them only to check that every variant ran (draw/triangle counts, probe values).

GPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes (`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.


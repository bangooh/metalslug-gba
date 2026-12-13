"""Final player map corrections before OBJ packing. Positions use the 75% grid."""
import numpy as np

# Only replace reviewed transparent pixels from the same source pose.
RESTORE = {
    7795: [(20, 9)],
    7796: [(23, 9)],
    7809: [(18, 11)],
    7810: [(18, 11)],
    7909: [(21, 12)],
    7965: [(21, 30)],
    7969: [(26, 21)],
    8149: [(25, 13), (25, 15)],
    8257: [(18, 6)],
    8262: [(18, 6)],
    8276: [(19, 7)],
    8294: [(25, 7)],
    8298: [(37, 10)],
    8302: [(43, 16)],
    8339: [(16, 7)],
    8399: [(18, 11)],
    8411: [(17, 11)],
    8421: [(16, 8)],
    8422: [(16, 8)],
    8474: [(15, 8), (15, 6)],
    8475: [(14, 6), (14, 8)],
    8476: [(15, 6), (15, 8)],
    8496: [(18, 16)],
    8497: [(27, 13)],
    8512: [(15, 20)],
    8518: [(20, 7), (20, 5)],
    8638: [(14, 8)],
    8655: [(18, 6)],
    8660: [(18, 6)],
    8661: [(18, 8)],
    8703: [(13, 10), (13, 12)],
}
# The original P-ROM uses different map IDs for identical pictures.
RETURN = {7738: 7732, 7737: 7733}
# Distinct shading in the two original Tarma poses, lost during review-v18.
SHADE = (8504, 8507)


class PlayerArt:
    def __init__(self, marco_7739):
        self.marco = marco_7739.copy()
        self.seen = set()
        self.reference = {}

    def apply(self, mid, original, reduced, scale):
        if mid in RETURN.values():
            self.reference[mid] = (original.copy(), reduced.copy())
            return reduced
        if mid in RETURN:
            source, pixels = self.reference[RETURN[mid]]
            if not np.array_equal(source, original):
                raise ValueError(f"Player pose no longer matches reference: {mid}")
            self.seen.add(mid)
            return pixels.copy()
        if mid in (7731, 7739):
            # 7731 is packed first, so read the later pose from the review stage.
            if mid == 7731:
                self.marco_source = original.copy()
                reduced = self.marco
            elif not (np.array_equal(self.marco_source, original)
                      and np.array_equal(self.marco, reduced)):
                raise ValueError("Marco duplicate pose or review changed")
            # Match the skin immediately in front of the eye in pose 7738.
            if reduced[6, 15] != 0xb or (mid == 7739 and self.reference[7732][1][6, 15] != 9):
                raise ValueError("Unexpected Marco eye shading")
            out = reduced.copy()
            out[6, 15] = 9
            self.seen.add(mid)
            return out
        if mid not in RESTORE and mid not in SHADE:
            return reduced
        baseline = scale(original)
        out = reduced.copy()
        if mid in SHADE:
            if list(baseline[18:21, 10]) != ([5, 7, 6] if mid == 8504 else [4, 5, 7]):
                raise ValueError(f"Unexpected Tarma shading: {mid}")
            out[18:21, 10] = baseline[18:21, 10]
        for x, y in RESTORE.get(mid, ()):
            if out[y, x] or not baseline[y, x]:
                raise ValueError(f"Stale face repair: {mid} at {(x, y)}")
            out[y, x] = baseline[y, x]
        self.seen.add(mid)
        return out

    def verify(self):
        if self.seen != set(RESTORE) | set(RETURN) | set(SHADE) | {7731, 7739}:
            raise ValueError("Incomplete player graphics pass")


def repack_crouches(generated, assets):
    """Rebuild all eight extreme-scale variants after the crouch edits."""
    import json
    from apply_hud_font_edit import generate, pix

    ledger = json.loads((generated / "scaled-drawing-source.json").read_text())
    selected = []
    for asset in assets:
        mid = asset["target"]["map_id"]
        entry = ledger["map_audit"][mid]
        x, y = asset["target"]["origin"]
        left, top, right, bottom = entry["scaled_bounds"]
        image = pix(asset["rows"])
        ys, xs = np.nonzero(image)
        out = np.zeros((bottom-top, right-left), np.uint8)
        if not ((ys+y >= top) & (ys+y < bottom) & (xs+x >= left) & (xs+x < right)).all():
            raise ValueError(f"Crouch bounds changed: {mid}")
        out[ys+y-top, xs+x-left] = image[ys, xs]
        rows = ["".join(format(v, "x") for v in row) for row in out]
        selected.append(dict(id=asset["id"], bounds=entry["scaled_bounds"],
                             target=dict(kind="scaled-map", source=entry["source"]),
                             original=rows, before_current=rows, after_padded=rows))
    generate(selected, final_assets=True)

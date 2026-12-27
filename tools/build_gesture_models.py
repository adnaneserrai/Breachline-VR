"""Builds src/client/resources/gesture_models.bin, the models of the gesture help.

Usage: python tools/build_gesture_models.py <package directory> <output file>

The package is @webxr-input-profiles/assets 1.0.20 from npm (MIT, see
licenses/webxr-input-profiles.txt). It provides the Touch Plus controllers and
the hand. The vendor logo is removed. The script fits the hand around the
controller, once for each control, and models the mannequin and the objects.
Needs numpy, scipy, scikit-image and Pillow.
"""

import io, json, struct, sys
import numpy as np
from PIL import Image
from scipy.optimize import least_squares
from scipy.spatial import cKDTree
from scipy.spatial.transform import Rotation as R
from skimage import measure

P = sys.argv[1] + "/dist/profiles/"


def load(p):
    b = open(p, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20 : 20 + n])
    o = 20 + n
    m = struct.unpack("<I", b[o : o + 4])[0]
    return j, b[o + 8 : o + 8 + m]


T = {5120: "i1", 5121: "u1", 5122: "i2", 5123: "u2", 5125: "u4", 5126: "f4"}
C = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def acc(j, b, i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    k = C[a["type"]]
    t = np.dtype("<" + T[a["componentType"]])
    o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    s = v.get("byteStride", 0) or t.itemsize * k
    r = np.stack([np.frombuffer(b, t, k, o + s * q) for q in range(a["count"])])
    if a.get("normalized"):
        r = r / np.iinfo(t).max
    return r


def M(t=(0, 0, 0), r=(0, 0, 0, 1), s=(1, 1, 1)):
    m = np.eye(4)
    m[:3, :3] = R.from_quat(r).as_matrix() * np.array(s)
    m[:3, 3] = t
    return m


def nm(n):
    return M(n.get("translation", (0, 0, 0)), n.get("rotation", (0, 0, 0, 1)), n.get("scale", (1, 1, 1)))


def controller(side):
    j, b = load(P + f"meta-quest-touch-plus/{side}.glb")
    par = {c: i for i, n in enumerate(j["nodes"]) for c in n.get("children", [])}
    out = {}
    idx = {n.get("name"): i for i, n in enumerate(j["nodes"])}
    for i, n in enumerate(j["nodes"]):
        if "mesh" not in n:
            continue
        q = j["meshes"][n["mesh"]]["primitives"][0]
        a = q["attributes"]
        W = nm(n)
        k = i
        while k in par:
            k = par[k]
            W = nm(j["nodes"][k]) @ W
        p = acc(j, b, a["POSITION"])
        nn = acc(j, b, a["NORMAL"])
        p = (np.c_[p, np.ones(len(p))] @ W.T)[:, :3]
        nn = nn @ W[:3, :3].T
        nn /= np.linalg.norm(nn, axis=1, keepdims=True)
        # pressed transforms: absolute max * inverse(min)
        nmn = j["nodes"][par[i]]["name"]
        mv = np.eye(4)
        if nmn.endswith("_value"):
            f = nmn[:-6]
            f = f if f + "_min" in idx else None
            if f and "axis" not in f:
                mv = nm(j["nodes"][idx[f + "_max"]]) @ np.linalg.inv(nm(j["nodes"][idx[f + "_min"]]))
        if n["name"] == "thumbstick":
            mv = nm(j["nodes"][idx["xr_standard_thumbstick_pressed_max"]]) @ np.linalg.inv(
                nm(j["nodes"][idx["xr_standard_thumbstick_pressed_min"]])
            )
        out[n["name"]] = dict(
            p=p, n=nn, uv=acc(j, b, a["TEXCOORD_0"]), i=acc(j, b, q["indices"]).reshape(-1, 3).astype(int), press=mv
        )
    out["_stick"] = nm(j["nodes"][idx["xr_standard_thumbstick_pressed_min"]])
    return out


def hand(side):
    j, b = load(P + f"generic-hand/{side}.glb")
    names = [j["nodes"][i]["name"] for i in j["skins"][0]["joints"]]
    rest = np.array([nm(j["nodes"][i]) for i in j["skins"][0]["joints"]])
    ib = acc(j, b, j["skins"][0]["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
    q = j["meshes"][0]["primitives"][0]
    a = q["attributes"]
    return dict(
        names=names,
        rest=rest,
        ib=ib,
        p=acc(j, b, a["POSITION"]),
        n=acc(j, b, a["NORMAL"]),
        i=acc(j, b, q["indices"]).reshape(-1, 3).astype(int),
        j=acc(j, b, a["JOINTS_0"]).astype(int),
        w=acc(j, b, a["WEIGHTS_0"]),
    )


c = controller("right")
h = hand("right")
N = h["names"]
I = {n: i for i, n in enumerate(N)}
par = [0] * 25
for f0, n in ((1, 4), (5, 5), (10, 5), (15, 5), (20, 5)):
    par[f0] = 0
    for k in range(1, n):
        par[f0 + k] = f0 + k - 1
loc = np.array([np.linalg.inv(h["rest"][par[i]]) @ h["rest"][i] if i else np.eye(4) for i in range(25)])


# sampled surface
def samp(p, n, i, m, rng=np.random.default_rng(1)):
    t = p[i]
    a = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1)
    k = rng.choice(len(i), m, p=a / a.sum())
    u = rng.random((m, 2))
    s = u.sum(1) > 1
    u[s] = 1 - u[s]
    w = np.c_[1 - u.sum(1), u]
    q = (t[k] * w[..., None]).sum(1)
    nn = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])[k]
    vn = (n[i][k] * w[..., None]).sum(1)
    nn *= np.sign((nn * vn).sum(1, keepdims=True))
    return q, nn / np.linalg.norm(nn, axis=1, keepdims=True)


S = {k: samp(v["p"], v["n"], v["i"], 20000 if k == "controller_mesh" else 1500) for k, v in c.items() if k[0] != "_"}
A = np.concatenate([s[0] for s in S.values()])
AN = np.concatenate([s[1] for s in S.values()])
surface = cKDTree(A)


def sd(q):
    d, k = surface.query(q, k=6)
    v = q[:, None] - A[k]
    s = np.sign(np.median((v * AN[k]).sum(-1), axis=1))
    return d[:, 0] * np.where(s == 0, 1, s)


def rx(a, b=0, g=0):
    m = np.eye(4)
    m[:3, :3] = R.from_euler("yzx", [b, g, -a]).as_matrix()
    return m


def fk(wr, ang):
    G = np.zeros((25, 4, 4))
    G[0] = wr
    for i in range(1, 25):
        G[i] = G[par[i]] @ loc[i] @ rx(*ang[i])
    return G


F = [5, 10, 15, 20]


def unpack(x):
    wr = np.eye(4)
    wr[:3, :3] = (R.from_matrix(np.array([[0, 1, 0], [0, 0, 1], [1, 0, 0]], float)) * R.from_rotvec(x[3:6])).as_matrix()
    wr[:3, 3] = x[:3]
    ang = np.zeros((25, 3))
    k = 6
    for f in F:
        ang[f + 1] = [x[k], x[k + 1], 0]
        ang[f + 2][0] = x[k + 2]
        ang[f + 3][0] = x[k + 3]
        k += 4
    ang[1] = x[k : k + 3]
    ang[2][0] = x[k + 3]
    ang[3][0] = x[k + 4]
    return wr, ang


RAD = {0: 0.0085}


def bones(G, f, n=5):
    pts = []
    for a, b in ((f + 1, f + 2), (f + 2, f + 3), (f + 3, f + 4)):
        for t in np.linspace(0.1, 1, n):
            pts.append(G[a][:3, 3] * (1 - t) + G[b][:3, 3] * t)
    return np.array(pts)


def tippad(G, t, dist):
    return G[t][:3, 3] - G[t][:3, 1] * dist


x0 = np.r_[
    0.045,
    0.075,
    0.005,
    0,
    0,
    0,
    0.5,
    0,
    0.6,
    0.3,
    0.9,
    0,
    1.1,
    0.7,
    0.95,
    0.02,
    1.1,
    0.7,
    1.0,
    0.08,
    1.1,
    0.7,
    0,
    0,
    0,
    0.2,
    0.2,
]
trig = S["trigger"][0]
tf = trig[np.argsort(trig[:, 1])[:150]].mean(0)
sq = c["squeeze"]["p"].mean(0)
st = S["thumbstick"][0]
Nst = c["_stick"][:3, 1]
stop = st[np.argsort(-(st @ Nst))[:300]].mean(0)


def cost(x, targets, ref=None, free=None, w=1):
    wr, ang = unpack(x)
    G = fk(wr, ang)
    r = []
    for f in F:
        d = sd(bones(G, f)) - 0.0085
        if f == 5:
            r += list(np.minimum(d, 0) * 60)
        else:
            r += list(np.where(d < 0, d * 130, d * 25))
    B = [bones(G, f, 4) for f in F]
    for a, b_ in zip(B, B[1:]):
        dd = np.linalg.norm(a[:, None] - b_[None], axis=2).min(1) - 0.0155
        r += list(np.minimum(dd, 0) * 90)
    # palm contact
    pm = np.array([G[f + 1][:3, 3] * (1 - t) + G[f][:3, 3] * t for f in F for t in (0, 0.35)])
    d = sd(pm) - 0.013
    r += list(np.where(d < 0, d * 60, d * 20))
    tp = np.array(
        [G[1][:3, 3] * (1 - t) + G[2][:3, 3] * t for t in (0.3, 0.7, 1)]
        + [G[2][:3, 3] * (1 - t) + G[3][:3, 3] * t for t in (0.3, 0.7, 1)]
        + [G[3][:3, 3] * (1 - t) + G[4][:3, 3] * t for t in (0.4, 0.8)]
    )
    d = sd(tp) - 0.009
    r += list(np.minimum(d, 0) * 60)
    it = targets["index"]
    r += list((G[8][:3, 3] * 0.35 + G[9][:3, 3] * 0.65 - G[9][:3, 1] * 0.0075 - it) * 180)
    th = targets["thumb"]
    r += list((G[4][:3, 3] * 0.8 + G[3][:3, 3] * 0.2 - G[4][:3, 1] * 0.0075 - th[0]) * 220)
    r += list((G[4][:3, 1] - th[1]) * 0.12)
    r += list((x[6:] - x0[6:]) * 0.05)
    r += list(x[3:6] * 0.1)
    lo = np.r_[[-0.1, -0.25, 0, 0] * 4, -0.6, -0.6, -0.6, -0.3, -0.1]
    hi = np.r_[[1.5, 0.25, 1.8, 1.3] * 4, 0.6, 0.6, 0.6, 0.9, 1.1]
    r += list(np.minimum(x[6:] - lo, 0) * 5) + list(np.maximum(x[6:] - hi, 0) * 5)
    if ref is not None:
        r += list((x - ref) * np.where(free, 0.02, 30))
    return np.array(r)


def solve(t, ref=None, free=None):
    s = least_squares(cost, x0 if ref is None else ref, kwargs=dict(targets=t, ref=ref, free=free), max_nfev=120)
    return s.x


hold = solve(dict(index=tf, thumb=(stop, Nst)))
wr, ang = unpack(hold)
G = fk(wr, ang)
fi = np.zeros(len(hold), bool)
fi[6:10] = True
ft = np.zeros(len(hold), bool)
ft[-5:] = True
pr = c["trigger"]["press"]
tp = (pr @ np.r_[tf, 1])[:3]
poses = {"hold": hold, "trigger": solve(dict(index=tp, thumb=(stop, Nst)), hold, fi)}
base = c["_stick"]


def stick(ax, down=0):  # tilt about stick x axis
    m = base @ M(r=R.from_euler("x", ax).as_quat()) @ np.linalg.inv(base)
    q = (m @ np.r_[stop, 1])[:3] - Nst * down
    return q, m[:3, :3] @ Nst


yv = c["_stick"][:3, 2]
for n, a, d in (("push", -0.35, 0), ("pull", 0.35, 0), ("click", 0, 0.002)):
    poses[n] = solve(dict(index=tf, thumb=stick(a, d)), hold, ft)
xb = S["b_button"][0]
an = S["b_button"][1]
top = an @ Nst > 0.8
poses["button"] = solve(dict(index=tf, thumb=(xb[top].mean(0), Nst)), hold, ft)
loose = hold.copy()
loose[10:22:4] *= 0.86
loose[12:22:4] *= 0.8
poses["loose"] = loose


def quat(m):
    return R.from_matrix(m[:3, :3]).as_quat()


class Prop:
    def __init__(s):
        s.v = []
        s.n = []
        s.u = []
        s.i = []

    def add(s, p, n, i, shade):
        o = sum(map(len, s.v))
        s.v.append(np.asarray(p, float))
        s.n.append(np.asarray(n, float))
        s.u.append(np.tile([-1.0, shade], (len(p), 1)))
        s.i.append(np.asarray(i) + o)

    def box(s, c, h, shade=1, rot=None, taper=(1, 1), bevel=0.15):
        # bevelled box; taper scales y,z at the +x end
        h = np.array(h, float)
        b = min(h) * bevel * 2
        m = np.eye(3) if rot is None else R.from_euler("xyz", rot, degrees=True).as_matrix()
        import itertools

        pts = []
        for sg in itertools.product((-1, 1), repeat=3):
            for ax in range(3):
                q = np.array(sg) * (h - b)
                q[ax] = sg[ax] * h[ax]
                if q[0] > 0:
                    q[1] *= taper[0]
                    q[2] *= taper[1]
                pts.append(q)
        from scipy.spatial import ConvexHull

        pts = np.array(pts)
        H = ConvexHull(pts)
        for f, e in zip(H.simplices, H.equations):
            s.add(pts[f] @ m.T + c, np.tile(e[:3] @ m.T, (3, 1)), [[0, 1, 2]], shade)

    def cyl(s, a, b, ra, rb, shade=1, k=20, caps=True):
        a = np.array(a, float)
        b = np.array(b, float)
        d = (b - a) / np.linalg.norm(b - a)
        x = np.cross(d, [0, 0, 1] if abs(d[2]) < 0.9 else [1, 0, 0])
        x /= np.linalg.norm(x)
        y = np.cross(d, x)
        t = np.arange(k) * 2 * np.pi / k
        n = np.outer(np.cos(t), x) + np.outer(np.sin(t), y)
        p = np.r_[a + n * ra, b + n * rb]
        i = []
        for q in range(k):
            r = (q + 1) % k
            i += [[q, r, q + k], [r, r + k, q + k]]
        s.add(p, np.r_[n, n], i, shade)
        if caps:
            for c, r_, sg in ((a, ra, -1), (b, rb, 1)):
                s.add(
                    np.r_[[c], c + n * r_],
                    np.tile(d * sg, (k + 1, 1)),
                    [[0, 1 + q, 1 + (q + 1) % k] for q in range(k)],
                    shade,
                )

    def ball(s, c, r, shade=1, k=18):
        r = np.broadcast_to(r, 3)
        p = []
        i = []
        for a in range(k // 2 + 1):
            for b in range(k):
                t = np.pi * a / (k // 2)
                f = 2 * np.pi * b / k
                p.append([np.sin(t) * np.cos(f), np.sin(t) * np.sin(f), np.cos(t)])
        for a in range(k // 2):
            for b in range(k):
                q = a * k + b
                w = a * k + (b + 1) % k
                i += [[q, w, q + k], [w, w + k, q + k]]
        p = np.array(p)
        n = p / r
        n /= np.linalg.norm(n, axis=1, keepdims=True)
        s.add(p * r + c, n, i, shade)

    def ring(s, c, R_, r, shade=1, k=24, m=8):
        p = []
        n = []
        i = []
        for a in range(k):
            for b in range(m):
                t = 2 * np.pi * a / k
                f = 2 * np.pi * b / m
                e = np.array([np.cos(t), 0, np.sin(t)])
                q = e * np.cos(f) + np.array([0, 1, 0]) * np.sin(f)
                p.append(e * R_ + q * r + c)
                n.append(q)
                A = a * m + b
                B = a * m + (b + 1) % m
                C = ((a + 1) % k) * m + b
                D = ((a + 1) % k) * m + (b + 1) % m
                i += [[A, B, C], [B, D, C]]
        s.add(p, n, i, shade)

    def out(s):
        p = np.concatenate(s.v)
        n = np.concatenate(s.n)
        u = np.concatenate(s.u)
        i = np.concatenate(s.i)
        k = np.unique(np.round(np.c_[p, n, u], 5), axis=0, return_inverse=True)
        q = k[0]
        return dict(p=q[:, :3], n=q[:, 3:6], uv=q[:, 6:], i=k[1].reshape(-1)[i])


def rifle():  # origin: pistol grip, x forward
    s = Prop()
    s.box((0.02, 0, 0.052), (0.115, 0.017, 0.024), 0.8)
    s.box((-0.012, 0, -0.022), (0.016, 0.013, 0.05), 0.6, (0, 12, 0))
    s.box((0.095, 0, 0.030), (0.026, 0.0145, 0.016), 0.7)
    s.cyl((-0.09, 0, 0.058), (-0.20, 0, 0.058), 0.013, 0.013, 0.65)
    s.box((-0.235, 0, 0.043), (0.055, 0.014, 0.034), 0.8, taper=(1, 0.75))
    s.box((-0.292, 0, 0.036), (0.006, 0.014, 0.045), 0.5)
    s.cyl((0.13, 0, 0.056), (0.31, 0, 0.056), 0.021, 0.019, 0.7, 12)
    for x in np.arange(0.15, 0.30, 0.03):
        s.cyl((x, 0, 0.056), (x + 0.006, 0, 0.056), 0.0235, 0.0235, 0.5, 12)
    s.cyl((0.31, 0, 0.058), (0.43, 0, 0.058), 0.0075, 0.0075, 0.55)
    s.cyl((0.43, 0, 0.058), (0.47, 0, 0.058), 0.011, 0.011, 0.45)
    s.box((0.375, 0, 0.076), (0.005, 0.003, 0.020), 0.5)
    s.box((0.02, 0, 0.080), (0.10, 0.010, 0.0045), 0.5)
    s.cyl((-0.02, 0, 0.105), (0.07, 0, 0.105), 0.018, 0.018, 0.55)
    s.box((0.025, 0, 0.090), (0.018, 0.008, 0.010), 0.5)
    s.ring((0.022, 0, 0.010), 0.017, 0.0028, 0.5)
    return s.out()


def magazine():  # origin: top end, hangs down
    s = Prop()
    s.box((0.002, 0, -0.035), (0.021, 0.0105, 0.040), 0.85, (0, -4, 0))
    s.box((0.009, 0, -0.105), (0.021, 0.0105, 0.036), 0.85, (0, -13, 0))
    s.box((0.017, 0, -0.143), (0.024, 0.0125, 0.005), 0.55, (0, -13, 0))
    s.box((0, 0, 0.008), (0.017, 0.006, 0.005), 1.25)
    for z in (-0.03, -0.06, -0.095):
        s.box((0.005 - z * 0.02, 0, z), (0.017, 0.0116, 0.003), 0.6, (0, -8, 0))
    return s.out()


def ak_x(px):  # measured on a side view of the game's weapon, 1500 pixels long
    return 0.5315 - px / 1690


def ak_z(px):
    return -0.030 + (360 - px) / 1690


def side_box(s, x, z, half_width, shade, rot=None, y=0.0, **more):
    """A box between two columns and two rows of that side view."""
    (x0, x1), (z0, z1) = map(ak_x, x), map(ak_z, z)
    half = (abs(x1 - x0) / 2, half_width, abs(z1 - z0) / 2)
    s.box(((x0 + x1) / 2, y, (z0 + z1) / 2), half, shade, *([rot] if rot else []), **more)


def ak():  # the frame of rifle(), for the weapons under a Kalashnikov
    s = Prop()
    metal, plastic = 0.55, 1.12
    bore = ak_z(118)
    s.cyl((ak_x(500), 0, bore), (ak_x(40), 0, bore), 0.0100, 0.0095, 0.50, 16)  # barrel
    s.cyl((ak_x(78), 0, bore), (ak_x(8), 0, bore), 0.0140, 0.0140, 0.42, 18)  # muzzle brake
    s.cyl((ak_x(300), 0, ak_z(152)), (ak_x(90), 0, ak_z(150)), 0.0032, 0.0032, 0.45, 10)  # rod
    side_box(s, (82, 118), (45, 128), 0.0085, metal)  # front sight
    for y in (-1, 1):
        side_box(s, (76, 98), (5, 50), 0.0016, 0.45, y=y * 0.0085)
    side_box(s, (85, 90), (12, 50), 0.0014, 0.7)
    side_box(s, (190, 222), (48, 135), 0.0100, metal, (0, 12, 0))  # gas block
    s.cyl((ak_x(290), 0, ak_z(65)), (ak_x(205), 0, ak_z(65)), 0.0115, 0.0115, metal, 16)
    side_box(s, (290, 497), (92, 192), 0.0225, plastic)  # lower handguard
    side_box(s, (290, 470), (188, 202), 0.0125, 0.6)
    for z in (124, 136, 148, 160):
        side_box(s, (350, 478), (z, z + 5), 0.0237, 0.7)
    side_box(s, (290, 432), (30, 88), 0.0175, plastic)  # upper handguard
    side_box(s, (290, 432), (18, 32), 0.0105, plastic)
    for x in range(296, 430, 22):
        side_box(s, (x, x + 11), (13, 20), 0.0105, 0.8)
    side_box(s, (300, 420), (38, 46), 0.0185, 0.4)
    side_box(s, (282, 344), (102, 160), 0.0250, 0.5)  # front ring
    side_box(s, (436, 545), (22, 95), 0.0140, metal)  # rear sight
    side_box(s, (470, 572), (8, 24), 0.0070, 0.5, (0, 3, 0))
    side_box(s, (500, 1012), (92, 205), 0.0195, metal)  # receiver
    side_box(s, (790, 1015), (195, 232), 0.0190, metal)
    side_box(s, (512, 615), (142, 190), 0.0207, 0.68)
    s.cyl((ak_x(930), 0, ak_z(82)), (ak_x(545), 0, ak_z(82)), 0.0245, 0.0245, 0.62, 20)  # cover
    s.cyl((ak_x(1005), 0, ak_z(108)), (ak_x(930), 0, ak_z(82)), 0.0120, 0.0245, 0.62, 20)
    for x in (605, 800, 890):
        s.cyl((ak_x(x + 8), 0, ak_z(82)), (ak_x(x), 0, ak_z(82)), 0.0258, 0.0258, 0.5, 20)
    side_box(s, (645, 855), (8, 24), 0.0110, 0.5)  # optic rail and its side mount
    for x in range(650, 850, 24):
        side_box(s, (x, x + 12), (3, 10), 0.0110, 0.5)
    for x in (655, 762):
        side_box(s, (x - 20, x + 20), (20, 70), 0.0040, 0.5, (-22, 0, 0), y=0.0200)
        side_box(s, (x - 22, x + 22), (68, 150), 0.0035, 0.5, y=0.0265)
    side_box(s, (665, 850), (150, 182), 0.0040, 0.45, y=0.0235)
    side_box(s, (690, 735), (52, 62), 0.0110, 0.9, y=-0.0320)  # charging handle
    # Trigger group and grip.
    side_box(s, (700, 752), (205, 278), 0.0075, metal)
    side_box(s, (730, 850), (298, 308), 0.0055, 0.5)
    side_box(s, (728, 738), (225, 305), 0.0055, 0.5)
    side_box(s, (840, 850), (250, 305), 0.0055, 0.5)
    side_box(s, (800, 811), (222, 285), 0.0035, 0.75, (0, -12, 0))
    side_box(s, (840, 945), (232, 478), 0.0150, plastic, (0, 12, 0), taper=(0.85, 1), bevel=0.45)
    for z in (300, 352, 404):
        side_box(s, (846 + (z - 300) // 4, 862 + (z - 300) // 4), (z, z + 34), 0.0130, plastic)
    # Stock, drawn slid in than in the side view.
    short = 130
    s.cyl((ak_x(1120), 0, ak_z(175)), (ak_x(1000), 0, ak_z(175)), 0.0195, 0.0195, 0.5, 18)
    side_box(s, (1065 - short, 1405 - short), (138, 255), 0.0200, plastic, bevel=0.4)
    side_box(s, (1070 - short, 1400 - short), (176, 183), 0.0207, 0.55)
    side_box(s, (1160 - short, 1395 - short), (285, 315), 0.0060, 0.8, (0, 12, 0))
    side_box(s, (1290 - short, 1400 - short), (318, 372), 0.0060, 0.8, (0, 38, 0))
    side_box(s, (1400 - short, 1470 - short), (128, 430), 0.0185, 0.45, (0, -3, 0), bevel=0.35)
    return s.out()


def ak_magazine():  # origin: top end, curves forward
    s = Prop()
    r, step, count = 0.357, 4.0, 10
    width = 0.0325
    for n in range(count):
        a = np.radians((n + 0.5) * step)
        x, z = r * (1 - np.cos(a)), -r * np.sin(a)
        turn = (0, -(n + 0.5) * step, 0)
        s.box((x, 0, z), (width, 0.0125, 0.0140), 1.05, turn, bevel=0.03)
        s.box((x, 0, z), (width + 0.0008, 0.0138, 0.0014), 0.75, turn)  # waffle ribs
        for d in (-0.021, 0.0, 0.021):
            s.box((x + d * np.cos(a), 0, z + d * np.sin(a)), (0.0014, 0.0138, 0.0135), 0.75, turn)
    a = np.radians(count * step)
    s.box((r * (1 - np.cos(a)), 0, -r * np.sin(a) - 0.003), (width + 0.003, 0.0148, 0.0045), 0.45, (0, -count * step, 0))
    return s.out()


def module_shotgun():
    # The short pump shotgun under that rifle, in the same frame. Measured on a
    # side view of the game's own model, like ak().
    s = Prop()
    s.cyl((0.400, 0, 0.038), (0.590, 0, 0.038), 0.0132, 0.0132, 0.55, 20)  # barrel
    s.cyl((0.400, 0, 0.006), (0.578, 0, 0.006), 0.0115, 0.0115, 0.65, 18)  # tube
    s.cyl((0.574, 0, 0.006), (0.594, 0, 0.006), 0.0145, 0.0130, 0.50, 18)
    s.cyl((0.566, 0, 0.038), (0.578, 0, 0.038), 0.0152, 0.0152, 0.45, 20)  # muzzle clamp
    s.box((0.572, 0, 0.022), (0.006, 0.0095, 0.0170), 0.45)
    s.box((0.572, 0, -0.018), (0.0045, 0.0060, 0.0120), 0.45)  # hand stop
    s.box((0.572, 0, -0.030), (0.0075, 0.0060, 0.0025), 0.45)
    s.box((0.345, 0, 0.011), (0.060, 0.0165, 0.0295), 0.62)  # receiver
    s.box((0.254, 0, 0.004), (0.034, 0.0160, 0.0220), 0.62)
    s.box((0.256, 0, 0.022), (0.036, 0.0150, 0.0110), 0.62, (0, -18, 0))
    s.box((0.2185, 0, 0.000), (0.0015, 0.0120, 0.0150), 0.25)
    s.box((0.352, -0.0170, 0.020), (0.034, 0.0012, 0.0095), 0.25)  # ejection port
    s.box((0.372, 0, -0.0190), (0.032, 0.0110, 0.0012), 0.22)  # loading port
    s.box((0.300, 0, -0.0200), (0.030, 0.0080, 0.0040), 0.5)  # trigger guard
    s.ring((0.268, 0, -0.0400), 0.0185, 0.0030, 0.5)
    s.box((0.262, 0, -0.0360), (0.0022, 0.0035, 0.0120), 0.8, (0, -14, 0))
    s.box((0.336, 0, 0.051), (0.066, 0.0110, 0.0060), 0.45)  # rail mount
    s.box((0.336, 0, 0.060), (0.066, 0.0145, 0.0050), 0.5)
    for x in (0.302, 0.372):
        s.box((x, 0.0160, 0.060), (0.0080, 0.0040, 0.0060), 0.4)
    return s.out()


def module_pump():  # origin: middle, around the tube
    s = Prop()
    s.cyl((-0.046, 0, -0.001), (0.046, 0, -0.001), 0.0215, 0.0205, 0.95, 22)
    s.cyl((-0.056, 0, -0.001), (-0.046, 0, -0.001), 0.0160, 0.0215, 0.95, 22)
    for x in np.arange(-0.040, 0.043, 0.0118):
        s.cyl((x, 0, -0.001), (x + 0.0030, 0, -0.001), 0.0226, 0.0226, 0.55, 22)
    for y in (-1, 1):
        s.box((-0.075, y * 0.0125, 0.012), (0.045, 0.0016, 0.0040), 0.5)  # action bars
    return s.out()


def grenade():  # origin centre of body
    s = Prop()
    s.ball((0, 0, 0), (0.030, 0.030, 0.034), 0.85)
    for z in (-0.014, 0, 0.014):
        s.cyl(
            (0, 0, z - 0.0014),
            (0, 0, z + 0.0014),
            0.0308 * np.sqrt(1 - (z / 0.036) ** 2),
            0.0308 * np.sqrt(1 - (z / 0.036) ** 2),
            0.55,
            24,
        )
    s.cyl((0, 0, 0.030), (0, 0, 0.050), 0.012, 0.010, 0.6)
    s.box((0.012, 0, 0.036), (0.005, 0.006, 0.028), 1.1, (0, -14, 0))
    return s.out()


def pin():
    s = Prop()
    s.ring((0, 0, 0), 0.014, 0.0024, 1.0)
    s.cyl((0.012, 0, 0), (0.034, 0, 0), 0.0018, 0.0018, 1.0)
    return s.out()


def knife():
    s = Prop()
    s.cyl((0, 0, -0.055), (0, 0, 0.050), 0.0125, 0.0135, 0.55, 12)
    for z in np.arange(-0.045, 0.045, 0.018):
        s.cyl((0, 0, z), (0, 0, z + 0.005), 0.0148, 0.0148, 0.4, 12)
    s.box((0, 0, 0.056), (0.030, 0.009, 0.005), 0.7)
    s.box((0.001, 0, 0.115), (0.016, 0.0024, 0.055), 1.3)
    s.box((0.004, 0, 0.184), (0.011, 0.0018, 0.018), 1.3, (0, 18, 0))
    return s.out()


def pick():
    s = Prop()
    s.cyl((0, 0, -0.075), (0, 0, 0.30), 0.0125, 0.0115, 0.75, 14)
    s.cyl((0, 0, -0.075), (0, 0, 0.05), 0.0148, 0.0140, 0.45, 14)
    s.cyl((0, 0, -0.082), (0, 0, -0.074), 0.018, 0.018, 0.5, 14)
    s.box((0, 0, 0.300), (0.022, 0.011, 0.016), 0.6)
    pts = [(0.015, 0.305), (0.06, 0.300), (0.105, 0.285), (0.145, 0.258)]
    w = [0.0085, 0.0075, 0.0055, 0.0018]
    for a, b, q, r in zip(pts, pts[1:], w, w[1:]):
        s.cyl((a[0], 0, a[1]), (b[0], 0, b[1]), q, r, 1.15, 10)
    s.box((-0.05, 0, 0.300), (0.032, 0.007, 0.008), 1.1, taper=(1, 1))
    s.box((-0.085, 0, 0.297), (0.007, 0.026, 0.004), 1.15)
    return s.out()


def goggles():
    s = Prop()
    for y in (-0.032, 0.032):
        s.cyl((-0.012, y, 0), (0.035, y, 0), 0.021, 0.019, 0.7)
        s.cyl((0.035, y, 0), (0.045, y, 0), 0.022, 0.022, 0.5)
        s.cyl((0.0452, y, 0), (0.0456, y, 0), 0.017, 0.017, 1.5)
    s.box((0.0, 0, 0.012), (0.016, 0.028, 0.010), 0.6)
    s.box((-0.014, 0, 0.034), (0.007, 0.010, 0.024), 0.55)
    return s.out()


def rope():
    s = Prop()
    for k in range(-26, 34):
        z = k * 0.012
        s.cyl((0, 0, z - 0.0065), (0.0, 0, z + 0.0065), 0.0118, 0.0095, 0.8 if k % 2 else 0.95, 10, False)
    return s.out()


def torso():
    g = 0.0095
    lo = np.array([-0.17, -0.26, -0.80])
    hi = np.array([0.17, 0.26, 0.18])
    ax = [np.arange(l, h, g) for l, h in zip(lo, hi)]
    X = np.stack(np.meshgrid(*ax, indexing="ij"), -1)

    def cap(a, b, ra, rb, sq=(1, 1, 1)):
        a = np.array(a, float)
        b = np.array(b, float)
        k = np.array(sq, float)
        P = (X - a) * k
        d = (b - a) * k
        h = np.clip((P @ d) / (d @ d), 0, 1)
        return np.linalg.norm(P - h[..., None] * d, axis=-1) - (ra + (rb - ra) * h)

    def sm(a, b, k):
        h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
        return b * (1 - h) + a * h - k * h * (1 - h)

    f = cap((0.004, 0, 0.055), (0.018, 0, -0.018), 0.098, 0.072, (0.98, 1.18, 1))
    f = sm(f, cap((0.045, 0, -0.055), (0.03, 0, -0.06), 0.035, 0.045), 0.05)
    f = np.minimum(f, 1e9)
    n = cap((-0.01, 0, -0.08), (-0.02, 0, -0.20), 0.052, 0.060)
    f = sm(f, n, 0.035)
    b = cap((-0.02, 0.155, -0.225), (-0.02, -0.155, -0.225), 0.058, 0.058)
    b = sm(b, cap((-0.005, 0.07, -0.31), (-0.01, 0.055, -0.54), 0.105, 0.088), 0.08)
    b = sm(b, cap((-0.005, -0.07, -0.31), (-0.01, -0.055, -0.54), 0.105, 0.088), 0.08)
    b = sm(b, cap((-0.01, 0.075, -0.66), (-0.01, -0.075, -0.66), 0.100, 0.100), 0.07)
    f = sm(f, b, 0.05)
    v, i, n, _ = measure.marching_cubes(f, 0, spacing=(g,) * 3)
    v += lo
    return dict(p=v, n=n, uv=np.tile([-1.0, 1.0], (len(v), 1)), i=i[:, ::-1])


def waist():  # hips and thighs with a belt, in the frame of torso()
    g = 0.0095
    X = np.stack(np.meshgrid(np.arange(-0.17, 0.19, g), np.arange(-0.26, 0.26, g), np.arange(-0.90, -0.42, g), indexing="ij"), -1)

    def cap(a, b, ra, rb):
        a, b = np.array(a, float), np.array(b, float)
        d = b - a
        h = np.clip(((X - a) @ d) / (d @ d), 0, 1)
        return np.linalg.norm(X - a - h[..., None] * d, axis=-1) - (ra + (rb - ra) * h)

    def sm(a, b, k):
        h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
        return b * (1 - h) + a * h - k * h * (1 - h)

    f = cap((-0.01, 0.070, -0.625), (-0.01, -0.070, -0.625), 0.100, 0.100)
    f = sm(f, cap((-0.008, 0.055, -0.545), (-0.008, -0.055, -0.545), 0.098, 0.098), 0.05)
    f = np.maximum(f, X[..., 2] + 0.500)
    for y in (0.085, -0.085):
        f = np.minimum(f, cap((-0.005, y, -0.68), (0.020, y * 1.08, -0.815), 0.080, 0.064))
    v, i, n, _ = measure.marching_cubes(f, 0, spacing=(g,) * 3)
    v += np.array([-0.17, -0.26, -0.90])
    s = Prop()
    s.add(v, n, i[:, ::-1], 1.0)
    low = v[np.abs(v[:, 2] + 0.600) < 0.012]
    rim = []
    for a in np.linspace(0, 2 * np.pi, 41):
        d = np.array([np.cos(a), np.sin(a)])
        aside = np.abs(low[:, 0] * d[1] - low[:, 1] * d[0])
        rim.append(d * ((low[:, :2] @ d)[aside < 0.012].max() - 0.002))
    for a, b in zip(rim, rim[1:]):
        s.cyl((*a, -0.600), (*b, -0.600), 0.0110, 0.0110, 2.2, 8)
    return s.out()


def case_base():  # the remote control case; origin: middle of its hinge, x toward the hinge
    s = Prop()
    s.box((-0.115, 0, -0.013), (0.115, 0.155, 0.013), 0.55)
    s.box((-0.085, 0, 0.001), (0.060, 0.130, 0.002), 1.3)
    s.box((-0.190, 0, 0.001), (0.022, 0.045, 0.002), 1.6)
    return s.out()


def case_lid():  # origin: the hinge; closed it lies over the base
    s = Prop()
    s.box((-0.115, 0, 0.011), (0.115, 0.155, 0.009), 0.7)
    s.box((-0.115, 0, 0.001), (0.095, 0.135, 0.002), 2.0)
    return s.out()


def mine():  # a claymore; origin: the ground between its legs, the front along +x
    s = Prop()
    for k in range(-2, 3):
        a = k * 0.26
        s.box((0.055 * np.cos(a) - 0.045, 0.110 * np.sin(a) * 1.25, 0.085), (0.014, 0.018, 0.042), 0.9, (0, 0, np.degrees(a)))
    for y in (-0.055, 0.055):
        for x in (-0.030, 0.045):
            s.cyl((0.002, y, 0.045), (x, y * 1.15, 0), 0.0030, 0.0030, 0.6, 8)
    s.cyl((0, 0, 0.125), (0, 0, 0.143), 0.006, 0.006, 1.5, 10)
    return s.out()


def turret():  # a mounted gun; origin: between its two handles
    s = Prop()
    s.box((0.17, 0, 0.0), (0.12, 0.048, 0.055), 0.75)
    s.box((0.035, 0, 0.0), (0.020, 0.105, 0.012), 0.6)
    s.cyl((0.29, 0, 0.010), (0.40, 0, 0.010), 0.038, 0.038, 0.6, 20)
    for k in range(6):
        a = k * np.pi / 3
        s.cyl((0.40, 0.026 * np.cos(a), 0.010 + 0.026 * np.sin(a)), (0.70, 0.026 * np.cos(a), 0.010 + 0.026 * np.sin(a)), 0.0085, 0.0085, 0.9, 10)
    s.cyl((0.66, 0, 0.010), (0.675, 0, 0.010), 0.040, 0.040, 0.5, 20)
    s.cyl((0.19, 0, -0.05), (0.19, 0, -0.26), 0.022, 0.028, 0.55, 14)
    for y in (-0.110, 0.110):
        s.cyl((0, y, -0.055), (0, y, 0.055), 0.0145, 0.0145, 0.5, 14)
        s.box((0.018, y, 0.0), (0.022, 0.008, 0.008), 0.6)
    return s.out()


def vest():
    s = Prop()
    for y in (0.048, -0.048):
        s.box((0.106, y, -0.36), (0.017, 0.036, 0.050), 0.8)
        s.box((0.121, y, -0.330), (0.006, 0.034, 0.014), 0.6)
    return s.out()


def pouch():
    s = Prop()
    for y in (0.045, 0.115):
        s.box((0.103 - (0.03 if y > 0.1 else 0), y, -0.655), (0.018, 0.028, 0.048), 0.9, (0, 0, 28 if y > 0.1 else 0))
        s.box(
            (0.120 - (0.036 if y > 0.1 else 0), y + (0.008 if y > 0.1 else 0), -0.625),
            (0.006, 0.026, 0.014),
            0.65,
            (0, 0, 28 if y > 0.1 else 0),
        )
    return s.out()


# Weapons use the frame of rifle(): the pistol grip at the origin, x forward, z up.
# Moving parts have their origin at the hinge, or where a hand takes them.
def machinegun():
    s = Prop()
    s.box((0.03, 0, 0.040), (0.140, 0.021, 0.026), 0.8)
    s.box((-0.012, 0, -0.022), (0.016, 0.013, 0.05), 0.6, (0, 12, 0))
    s.box((0.055, 0, 0.068), (0.085, 0.026, 0.004), 1.0)  # feed tray
    s.box((-0.16, 0, 0.040), (0.055, 0.015, 0.022), 0.65, taper=(1, 1.1))
    s.box((-0.265, 0, 0.026), (0.055, 0.016, 0.046), 0.75, taper=(1, 0.6))
    s.cyl((0.17, 0, 0.050), (0.36, 0, 0.050), 0.018, 0.016, 0.65, 12)
    s.cyl((0.36, 0, 0.050), (0.60, 0, 0.050), 0.0095, 0.0095, 0.5, 12)
    s.cyl((0.60, 0, 0.050), (0.65, 0, 0.050), 0.014, 0.015, 0.45, 12)
    s.cyl((0.20, 0, 0.022), (0.47, 0, 0.022), 0.0065, 0.0065, 0.5, 10)
    for y in (-1, 1):
        s.cyl((0.45, y * 0.012, 0.025), (0.40, y * 0.060, -0.150), 0.0055, 0.0055, 0.55, 8)
    s.box((0.50, 0, 0.078), (0.004, 0.003, 0.020), 0.5)
    s.ring((0.022, 0, 0.004), 0.017, 0.0028, 0.5)
    return s.out()


def cover():  # origin: hinge at the front, lies along -x
    s = Prop()
    s.box((-0.082, 0, 0.004), (0.084, 0.024, 0.011), 0.9)
    s.box((-0.090, 0, 0.018), (0.050, 0.010, 0.004), 0.6)
    s.box((-0.168, 0, 0.004), (0.007, 0.027, 0.007), 0.55)
    return s.out()


def ammobox():  # origin: middle
    s = Prop()
    s.box((0, 0, 0), (0.052, 0.030, 0.048), 0.8, bevel=0.1)
    s.box((0, 0, 0.050), (0.054, 0.032, 0.005), 0.55)
    for x in (-0.026, 0, 0.026):
        s.box((x, 0, -0.004), (0.004, 0.0315, 0.036), 0.6)
    return s.out()


def cartridge(s, c, d, size=1):
    c, d = np.array(c, float), np.array(d, float)
    s.cyl(c - d * 0.030 * size, c + d * 0.008 * size, 0.0056 * size, 0.0052 * size, 1.1, 10)
    s.cyl(c + d * 0.008 * size, c + d * 0.014 * size, 0.0052 * size, 0.0036 * size, 1.1, 10)
    s.cyl(c + d * 0.014 * size, c + d * 0.031 * size, 0.0036 * size, 0.0008 * size, 0.7, 10)


def belt():  # origin: the end that stays in the box, free end along -y
    s = Prop()
    for k in range(7):
        cartridge(s, (0.004, -0.0125 * k, 0), (1, 0, 0))
        s.box((-0.006, -0.0125 * k - 0.006, 0), (0.008, 0.0062, 0.0030), 0.5)
    return s.out()


def charging_handle():  # origin: the knob
    s = Prop()
    s.cyl((0, -0.024, 0), (0, 0.008, 0), 0.0055, 0.0055, 0.8, 12)
    s.cyl((0, 0.004, 0), (0, 0.020, 0), 0.0085, 0.0085, 0.9, 14)
    return s.out()


def launcher():  # the fixed part of a launcher under rifle()
    s = Prop()
    s.box((0.142, 0, 0.018), (0.022, 0.017, 0.022), 0.7)
    s.ring((0.128, 0, -0.012), 0.014, 0.0026, 0.6)
    s.box((0.215, 0, 0.034), (0.095, 0.007, 0.004), 0.6)
    return s.out()


def launcher_tube():  # origin: rear end, closed at the launcher
    s = Prop()
    s.cyl((0, 0, 0), (0.165, 0, 0), 0.0245, 0.0245, 0.85, 20, False)
    s.cyl((0.165, 0, 0), (0, 0, 0), 0.0205, 0.0205, 0.35, 20, False)
    for x in np.arange(0.020, 0.13, 0.016):
        s.cyl((x, 0, 0), (x + 0.007, 0, 0), 0.0265, 0.0265, 0.6, 20)
    return s.out()


def round40():  # origin: middle, points along x
    s = Prop()
    s.cyl((-0.040, 0, 0), (0.006, 0, 0), 0.0195, 0.0195, 1.15, 18)
    s.cyl((0.006, 0, 0), (0.022, 0, 0), 0.0190, 0.0175, 0.8, 18)
    s.ball((0.022, 0, 0), (0.024, 0.0175, 0.0175), 0.9)
    s.cyl((-0.043, 0, 0), (-0.039, 0, 0), 0.0212, 0.0212, 0.9, 18)
    return s.out()


def shotgun():
    s = Prop()
    s.box((0.045, 0, 0.040), (0.115, 0.017, 0.026), 0.8)
    s.box((-0.012, 0, -0.022), (0.016, 0.013, 0.05), 0.6, (0, 12, 0))
    s.cyl((0.16, 0, 0.054), (0.56, 0, 0.054), 0.0115, 0.0115, 0.6, 14)
    s.cyl((0.16, 0, 0.027), (0.51, 0, 0.027), 0.0125, 0.0125, 0.5, 14)
    s.cyl((0.51, 0, 0.027), (0.525, 0, 0.027), 0.0145, 0.0145, 0.6, 14)
    s.box((-0.16, 0, 0.026), (0.095, 0.014, 0.022), 0.7, taper=(1, 0.8))
    s.box((-0.265, 0, 0.016), (0.014, 0.015, 0.045), 0.5)
    s.box((0.085, 0, 0.013), (0.036, 0.0110, 0.0025), 0.25)  # loading port
    s.box((0.070, 0.0165, 0.048), (0.030, 0.0020, 0.009), 0.3)
    s.box((0.55, 0, 0.069), (0.003, 0.003, 0.005), 0.9)
    s.ring((0.022, 0, 0.004), 0.017, 0.0028, 0.5)
    return s.out()


def pump():  # origin: middle, on the tube
    s = Prop()
    s.cyl((-0.062, 0, 0), (0.062, 0, 0), 0.0225, 0.0225, 0.9, 18)
    for x in np.arange(-0.054, 0.055, 0.0135):
        s.cyl((x - 0.003, 0, 0), (x + 0.003, 0, 0), 0.0245, 0.0245, 0.6, 18)
    return s.out()


def shell():  # origin: middle, points along x
    s = Prop()
    s.cyl((-0.034, 0, 0), (-0.018, 0, 0), 0.0112, 0.0112, 1.3, 16)
    s.cyl((-0.018, 0, 0), (0.034, 0, 0), 0.0106, 0.0106, 0.75, 16)
    s.cyl((-0.0365, 0, 0), (-0.034, 0, 0), 0.0125, 0.0125, 1.3, 16)
    return s.out()


def lever():  # origin: its pivot in front of the grip, around the fist
    s = Prop()
    pts = [(0, 0), (0.004, -0.034), (-0.020, -0.052), (-0.030, -0.098), (-0.066, -0.108), (-0.078, -0.060), (-0.062, -0.030)]
    for a, b in zip(pts, pts[1:]):
        s.cyl((a[0], 0, a[1]), (b[0], 0, b[1]), 0.0052, 0.0052, 0.85, 10)
        s.ball((b[0], 0, b[1]), 0.0052, 0.85, 10)
    return s.out()


def break_stock():
    s = Prop()
    s.box((0.045, 0, 0.034), (0.050, 0.019, 0.026), 0.8)
    s.box((-0.012, 0, -0.022), (0.016, 0.013, 0.05), 0.6, (0, 12, 0))
    s.box((-0.13, 0, 0.018), (0.095, 0.015, 0.024), 0.7, taper=(1, 0.8))
    s.box((-0.232, 0, 0.008), (0.012, 0.016, 0.044), 0.5)
    s.box((0.100, 0, 0.006), (0.016, 0.012, 0.008), 0.7)
    s.ring((0.022, 0, 0.002), 0.017, 0.0028, 0.5)
    return s.out()


def break_barrel():  # origin: hinge, the breech is at (-0.012, 0, 0.036)
    s = Prop()
    s.cyl((-0.012, 0, 0.036), (0.27, 0, 0.036), 0.0265, 0.0235, 0.8, 20, False)
    s.cyl((0.27, 0, 0.036), (-0.012, 0, 0.036), 0.0205, 0.0205, 0.3, 20, False)
    s.box((0.085, 0, 0.012), (0.070, 0.017, 0.012), 0.6)
    s.box((0.25, 0, 0.064), (0.004, 0.003, 0.008), 0.9)
    return s.out()


def revolver():
    s = Prop()
    s.box((-0.010, 0, -0.030), (0.016, 0.013, 0.050), 0.55, (0, 14, 0))
    s.box((0.000, 0, 0.034), (0.012, 0.010, 0.026), 0.8)
    s.box((0.045, 0, 0.060), (0.045, 0.008, 0.005), 0.8)
    s.box((0.045, 0, 0.011), (0.040, 0.008, 0.005), 0.8)
    s.box((0.090, 0, 0.038), (0.010, 0.010, 0.026), 0.8)
    s.cyl((0.095, 0, 0.046), (0.26, 0, 0.046), 0.0100, 0.0095, 0.75, 14)
    s.box((0.18, 0, 0.030), (0.080, 0.006, 0.008), 0.65)
    s.box((0.25, 0, 0.060), (0.007, 0.002, 0.006), 0.5)
    s.box((-0.012, 0, 0.066), (0.007, 0.004, 0.012), 0.6, (0, -30, 0))
    s.ring((0.022, 0, -0.008), 0.017, 0.0026, 0.6)
    return s.out()


def cylinder():  # origin: middle, its axis along x
    s = Prop()
    s.cyl((-0.024, 0, 0), (0.024, 0, 0), 0.0215, 0.0215, 0.9, 24)
    for k in range(6):
        t = k * np.pi / 3
        s.cyl((-0.0246, np.cos(t) * 0.0135, np.sin(t) * 0.0135), (-0.0243, np.cos(t) * 0.0135, np.sin(t) * 0.0135), 0.0055, 0.0055, 0.15, 12)
        t += np.pi / 6
        s.cyl((-0.004, np.cos(t) * 0.0212, np.sin(t) * 0.0212), (0.0245, np.cos(t) * 0.0212, np.sin(t) * 0.0212), 0.0040, 0.0040, 0.45, 8)
    return s.out()


def loader():  # origin: middle, the rounds point along x
    s = Prop()
    s.cyl((-0.034, 0, 0), (-0.022, 0, 0), 0.0190, 0.0190, 0.6, 18)
    s.cyl((-0.046, 0, 0), (-0.034, 0, 0), 0.0080, 0.0095, 0.8, 14)
    for k in range(6):
        t = k * np.pi / 3
        cartridge(s, (0.005, np.cos(t) * 0.0135, np.sin(t) * 0.0135), (1, 0, 0), 0.92)
    return s.out()


def sniper():
    s = Prop()
    s.box((0.045, 0, 0.040), (0.135, 0.017, 0.022), 0.8)
    s.box((-0.012, 0, -0.022), (0.016, 0.013, 0.05), 0.6, (0, 12, 0))
    s.box((0.125, 0, -0.012), (0.034, 0.012, 0.034), 0.6)
    s.box((-0.19, 0, 0.026), (0.105, 0.015, 0.030), 0.7, taper=(1, 0.7))
    s.cyl((0.18, 0, 0.050), (0.70, 0, 0.050), 0.0125, 0.0100, 0.6, 14)
    s.cyl((0.70, 0, 0.050), (0.76, 0, 0.050), 0.0170, 0.0170, 0.45, 14)
    s.cyl((-0.03, 0, 0.108), (0.15, 0, 0.108), 0.0165, 0.0165, 0.55, 18)
    s.cyl((0.15, 0, 0.108), (0.20, 0, 0.108), 0.0165, 0.0250, 0.55, 18)
    s.cyl((-0.06, 0, 0.108), (-0.03, 0, 0.108), 0.0205, 0.0205, 0.45, 18)
    for x in (0.0, 0.12):
        s.box((x, 0, 0.080), (0.010, 0.010, 0.018), 0.5)
    s.ring((0.022, 0, 0.004), 0.017, 0.0028, 0.5)
    return s.out()


def bolt():  # origin: on its axis, the handle points right and down when locked
    s = Prop()
    s.cyl((-0.040, 0, 0), (0.060, 0, 0), 0.0115, 0.0115, 1.2, 16)
    s.cyl((0, -0.006, -0.002), (0, -0.044, -0.030), 0.0050, 0.0050, 1.0, 12)
    s.ball((0, -0.050, -0.035), 0.0110, 0.9, 16)
    return s.out()


def rpg():  # the front grip is at the origin
    s = Prop()
    s.cyl((-0.56, 0, 0.075), (0.10, 0, 0.075), 0.0230, 0.0230, 0.75, 20, False)
    s.cyl((0.10, 0, 0.075), (-0.56, 0, 0.075), 0.0195, 0.0195, 0.3, 20, False)
    s.cyl((-0.30, 0, 0.075), (-0.08, 0, 0.075), 0.0300, 0.0300, 0.55, 20)
    s.cyl((-0.64, 0, 0.075), (-0.56, 0, 0.075), 0.0420, 0.0230, 0.6, 20, False)
    s.box((-0.012, 0, -0.012), (0.016, 0.013, 0.055), 0.6, (0, 12, 0))
    s.box((0.0, 0, 0.046), (0.035, 0.010, 0.010), 0.6)
    s.box((-0.15, 0, -0.002), (0.014, 0.012, 0.046), 0.6, (0, 10, 0))
    s.box((0.03, 0.026, 0.118), (0.004, 0.003, 0.022), 0.5)
    s.ring((0.022, 0, 0.012), 0.017, 0.0028, 0.5)
    return s.out()


def rocket():  # origin: rear end of the warhead, the tail along -x
    s = Prop()
    s.cyl((-0.20, 0, 0), (0, 0, 0), 0.0165, 0.0165, 0.7, 16)
    s.cyl((0, 0, 0), (0.045, 0, 0), 0.0190, 0.0420, 0.85, 20)
    s.cyl((0.045, 0, 0), (0.085, 0, 0), 0.0420, 0.0420, 0.85, 20)
    s.cyl((0.085, 0, 0), (0.19, 0, 0), 0.0420, 0.0100, 0.85, 20)
    s.cyl((0.19, 0, 0), (0.205, 0, 0), 0.0100, 0.0070, 0.5, 14)
    return s.out()


def flare():  # origin: middle, the cap end along +x
    s = Prop()
    s.cyl((-0.11, 0, 0), (0.085, 0, 0), 0.0150, 0.0150, 0.8, 18)
    for x in (-0.09, 0.02):
        s.cyl((x, 0, 0), (x + 0.012, 0, 0), 0.0156, 0.0156, 0.5, 18)
    s.cyl((0.085, 0, 0), (0.10, 0, 0), 0.0120, 0.0120, 1.3, 18)
    return s.out()


def flare_cap():  # origin: middle
    s = Prop()
    s.cyl((-0.020, 0, 0), (0.022, 0, 0), 0.0170, 0.0170, 0.6, 18)
    return s.out()


body = torso()
props = [body, vest(), pouch(), rifle(), magazine(), grenade(), pin(), knife(), pick(), goggles(), rope()]
props += [machinegun(), cover(), ammobox(), belt(), charging_handle(), launcher(), launcher_tube(), round40()]
props += [shotgun(), pump(), shell(), lever(), break_stock(), break_barrel(), revolver(), cylinder(), loader()]
props += [sniper(), bolt(), rpg(), rocket(), flare(), flare_cap(), ak(), ak_magazine(), module_shotgun(), module_pump(), waist(), case_base(), case_lid(), mine(), turret()]
R_, L_ = controller("right"), controller("left")
order = lambda c, a, b: [c[k] for k in ("controller_mesh", "thumbstick", "trigger", "squeeze", a, b)]
meshes = order(R_, "a_button", "b_button") + order(L_, "x_button", "y_button")
h_ = hand("right")
# The hand comes in parts, so that a finger can light up with the button it presses.
part_of = np.zeros(25, int)
part_of[2:5] = 1  # thumb
part_of[6:10] = 2  # index finger
for first in (10, 15, 20):
    part_of[first + 1 : first + 5] = 3  # the fingers around the grip
owner = part_of[h_["j"][np.arange(len(h_["p"])), h_["w"].argmax(1)]]
owner = np.sort(owner[h_["i"]], axis=1)[:, 1]
for part in range(4):
    used, faces = np.unique(h_["i"][owner == part], return_inverse=True)
    meshes.append(
        dict(
            p=h_["p"][used],
            n=h_["n"][used],
            uv=np.tile([-1.0, 1.0], (len(used), 1)),
            i=faces.reshape(-1, 3),
            j=h_["j"][used],
            w=h_["w"][used],
        )
    )
meshes += props
o = bytearray(b"GDM1")
names = ["hold", "loose", "trigger", "push", "pull", "click", "button"]
o += struct.pack("<4I", len(meshes), 25, len(names), 1024)
for m in meshes:
    v = len(m["p"])
    pr = m.get("press", np.eye(4))
    i = np.asarray(m["i"]).reshape(-1)
    assert v < 65536
    a = np.zeros(v, dtype=[("p", "<f4", 3), ("n", "<f4", 3), ("u", "<f4", 2), ("j", "u1", 4), ("w", "u1", 4)])
    a["p"] = m["p"]
    a["n"] = m["n"] / np.linalg.norm(m["n"], axis=1, keepdims=True)
    a["u"] = m["uv"]
    if "j" in m:
        w = np.round(m["w"] / m["w"].sum(1, keepdims=True) * 255).astype(int)
        w[np.arange(v), w.argmax(1)] += 255 - w.sum(1)
        a["j"] = m["j"]
        a["w"] = w
    else:
        a["w"][:, 0] = 255
    o += struct.pack("<2I7f", v, len(i), *quat(pr), *pr[:3, 3]) + a.tobytes() + i.astype("<u2").tobytes()
    if len(i) % 2:
        o += b"\0\0"
X_ = np.diag([-1.0, 1, 1, 1])
L_["_stick"] = X_ @ R_["_stick"] @ X_  # the left file turns this node upside down
for c in (R_, L_):
    o += struct.pack("<7f", *quat(c["_stick"]), *c["_stick"][:3, 3])
o += (
    np.array(par, "<i4").tobytes() + h_["ib"][:, :3].astype("<f4").tobytes() + loc[:, :3, 3].astype("<f4").tobytes()
)
for n in names:
    wr, ang = unpack(poses[n])
    o += struct.pack("<3f", *wr[:3, 3])
    for k in range(25):
        o += struct.pack("<4f", *quat(wr if k == 0 else loc[k] @ rx(*ang[k])))
runs = 0
for s_ in ("right", "left"):
    j, b = load(P + f"meta-quest-touch-plus/{s_}.glb")
    v = j["bufferViews"][j["images"][0]["bufferView"]]
    im = Image.open(io.BytesIO(b[v.get("byteOffset", 0) :][: v["byteLength"]])).convert("L")
    if s_ == "right":
        im.paste(im.getpixel((640, 1900)), (670, 1850, 800, 1980))  # vendor logo
    px = np.array(im.resize((1024, 1024), Image.LANCZOS))
    px = (np.round(px / 12) * 12).clip(0, 255).astype(np.uint8).reshape(-1)
    e = np.r_[np.flatnonzero(np.diff(px)), len(px) - 1]
    st = np.r_[0, e[:-1] + 1]
    L = []
    for x, y in zip(st, e):
        n = y - x + 1
        while n:
            k = min(n, 65535)
            L.append((px[x], k))
            n -= k
    o += struct.pack("<I", len(L)) + b"".join(struct.pack("<BBH", a, 0, k) for a, k in L)
    runs += len(L)
open(sys.argv[2], "wb").write(o)
print(len(o), "bytes")

# Скейтборд (меш для видимой доски). Запуск:
#   blender -b --factory-startup -P gen_board.py -- --out <абсолютная папка> [--render]
# Рефы (размеры уличной доски): дека 31.5" × 8.0" (0.80 × 0.203 м), 7 слоёв ≈ 11 мм, колёсная база ≈ 14.25" (0.362 м),
# кики ≈ 0.15 м, конкейв ≈ 10 мм, носовой кик чуть длиннее хвостового; колёса 54–56 мм × 32 мм; подвеска: хэнгер ≈ 140 мм, ось ≈ 215 мм.
# Выход: skateboard.glb, skateboard.blend, board_mesh.hpp (для хоста), рендеры.
# Blender-оси: X нос, Y влево, Z вверх; pivot = центр верха деки. В board_mesh.hpp вершины уже в осях хоста (x вправо, y вверх, z назад).
import bpy, bmesh, math, sys, os
from mathutils import Vector, Matrix
argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
out = os.path.abspath(argv[argv.index('--out') + 1] if '--out' in argv else os.getcwd())
os.makedirs(out, exist_ok=True)
for o in list(bpy.data.objects): bpy.data.objects.remove(o)

# ---------- параметры ----------
H, W, T = 0.400, 0.2032, 0.011        # полудлина, ширина, толщина деки
K_NOSE, K_TAIL, KICK = 0.165, 0.140, math.radians(27)
CONC = 0.0105                          # подъём бортов (конкейв)
WB = 0.1810                            # полурасстояние осей
WR, WW = 0.0275, 0.032                 # колесо: радиус, ширина
AXLE_Z = -(T + 0.019 + 0.0215)         # ось ниже верха деки
HANGER = 0.140

# ---------- материалы ----------
MATS = [('Grip', (0.06, 0.06, 0.068), 0.9, 0.0), ('Paint', (0.05, 0.42, 0.50), 0.45, 0.0), ('WoodEdge', (0.62, 0.45, 0.26), 0.6, 0.0),
        ('Stripe', (0.94, 0.90, 0.78), 0.45, 0.0), ('Metal', (0.66, 0.68, 0.71), 0.35, 1.0), ('Wheel', (0.93, 0.78, 0.18), 0.4, 0.0),
        ('Hub', (0.12, 0.12, 0.14), 0.5, 0.2), ('Bushing', (0.88, 0.40, 0.12), 0.7, 0.0)]
MAT = {}
for n, c, r, m in MATS:
    mt = bpy.data.materials.new(n); mt.use_nodes = True; b = mt.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*c, 1); b.inputs['Roughness'].default_value = r; b.inputs['Metallic'].default_value = m
    mt.diffuse_color = (*c, 1); MAT[n] = mt
IDX = {n: i for i, (n, *_ ) in enumerate(MATS)}
def link(name, bm, mat=None):
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free(); ob = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(ob)
    for n, *_ in MATS: ob.data.materials.append(MAT[n])   # слоты в порядке MATS: индекс = IDX
    if mat:
        for p in me.polygons: p.material_index = IDX[mat]
    return ob
def modifier(ob, kind, **kw):
    m = ob.modifiers.new(kind.title(), kind)
    for k, v in kw.items(): setattr(m, k, v)
    return m
def apply_all(ob):
    bpy.context.view_layer.objects.active = ob
    for m in list(ob.modifiers): bpy.ops.object.modifier_apply(modifier=m.name)

# ---------- дека ----------
def deck_surface(x, t):
    """Верх деки в точке (x, t∈[-1,1]) → (x, y, z)."""
    s = abs(x); k = K_NOSE if x > 0 else K_TAIL
    flat_end = H - k; d = max(0.0, (s - flat_end) / k)
    zp = k * math.tan(KICK) * d * d / 2.0                       # плавный загиб: угол растёт линейно
    w = W / 2.0 * (1.0 - 0.07 * d * d)                           # лёгкое сужение в кике
    e = max(0.0, (s - (H - 0.10)) / 0.10)                       # скругление торца
    w *= (max(0.0, 1.0 - e ** 2.4)) ** (1.0 / 2.4)   # скруглённый торец
    w = max(w, 0.032)
    env = 1.0 - 0.92 * d                                        # конкейв затухает к концам
    return x, t * w, zp + CONC * env * (t ** 2) - CONC * env * 0.0
NX, NY = 96, 16
bm = bmesh.new(); grid = []
for i in range(NX + 1):
    u = i / NX; x = -H + 2 * H * (0.5 - 0.5 * math.cos(math.pi * u)) * 0.0 + 2 * H * u   # равномерно по длине
    grid.append([bm.verts.new(deck_surface(x, -1 + 2 * j / NY)) for j in range(NY + 1)])
for i in range(NX):
    for j in range(NY): bm.faces.new((grid[i][j], grid[i + 1][j], grid[i + 1][j + 1], grid[i][j + 1]))
bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
deck = link('deck', bm)
modifier(deck, 'SOLIDIFY', thickness=T, offset=-1.0, use_even_offset=True)
modifier(deck, 'BEVEL', width=0.0018, segments=2, limit_method='ANGLE', angle_limit=math.radians(50))
apply_all(deck)
bm = bmesh.new(); bm.from_mesh(deck.data); bm.faces.ensure_lookup_table()
for f in bm.faces:
    n = f.normal; c = f.calc_center_median()
    if n.z > 0.45: f.material_index = IDX['Grip']
    elif n.z < -0.45:
        f.material_index = IDX['Paint']
        a = abs(c.x)
        if (0.292 < a < 0.306) or (0.318 < a < 0.326): f.material_index = IDX['Stripe']   # две полосы у каждого кика
    else: f.material_index = IDX['WoodEdge']
bm.to_mesh(deck.data); bm.free()
parts = [deck]

# ---------- примитивы ----------
def box(name, size, loc, mat, bevel=0.0015, rot=None):
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=size, verts=bm.verts)
    ob = link(name, bm, mat); ob.location = loc
    if rot: ob.rotation_euler = rot
    if bevel: modifier(ob, 'BEVEL', width=bevel, segments=2); apply_all(ob)
    return ob
def cyl(name, r, depth, loc, axis, mat, seg=28, bevel=0.0, rot=None):
    bm = bmesh.new(); bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=r, radius2=r, depth=depth)
    ob = link(name, bm, mat); ob.location = loc
    ob.rotation_euler = {'x': (0, math.radians(90), 0), 'y': (math.radians(90), 0, 0), 'z': (0, 0, 0)}[axis] if rot is None else rot
    if bevel: modifier(ob, 'BEVEL', width=bevel, segments=3); apply_all(ob)
    return ob

# ---------- подвеска и колёса (два узла, кингпины к центру) ----------
def truck(sx):
    """sx = +1 нос, −1 хвост. x вдоль доски, y поперёк (влево +)."""
    x0 = sx * WB; zb = -T                      # плоскость низа деки
    plate = box(f'baseplate_{sx}', (0.066, 0.052, 0.006), (x0, 0, zb - 0.003), 'Metal', 0.0014)
    parts.append(plate)
    # болты: 4 гайки под плитой по паттерну 2.125" × 1.625"
    for bx in (-0.027, 0.027):
        for by in (-0.0206, 0.0206): parts.append(cyl(f'nut_{sx}_{bx}_{by}', 0.0042, 0.004, (x0 + bx, by, zb - 0.008), 'z', 'Metal', 6))
    # корпус под плитой (пивот), хэнгер, кингпин
    body = box(f'pivot_{sx}', (0.034, 0.036, 0.017), (x0 - sx * 0.006, 0, zb - 0.0145), 'Metal', 0.003); parts.append(body)
    hanger = box(f'hanger_{sx}', (0.040, HANGER, 0.022), (x0 + sx * 0.002, 0, AXLE_Z + 0.002), 'Metal', 0.006); parts.append(hanger)
    barrel = cyl(f'barrel_{sx}', 0.0125, 0.040, (x0 + sx * 0.002, 0, AXLE_Z + 0.002), 'y', 'Metal', 24, 0.002); parts.append(barrel)
    axle = cyl(f'axle_{sx}', 0.0045, 0.218, (x0 + sx * 0.002, 0, AXLE_Z), 'y', 'Metal', 12); parts.append(axle)
    tilt = math.radians(32) * -sx               # кингпин наклонён к центру доски
    kp = cyl(f'kingpin_{sx}', 0.0058, 0.046, (x0 - sx * 0.010, 0, zb - 0.026), 'z', 'Metal', 12, rot=(0, tilt, 0)); parts.append(kp)
    parts.append(cyl(f'bushA_{sx}', 0.0125, 0.011, (x0 - sx * 0.012, 0, zb - 0.0305), 'z', 'Bushing', 20, 0.001, rot=(0, tilt, 0)))
    parts.append(cyl(f'bushB_{sx}', 0.0115, 0.009, (x0 - sx * 0.0145, 0, zb - 0.041), 'z', 'Bushing', 20, 0.001, rot=(0, tilt, 0)))
    for sy in (-1, 1):
        yc = sy * (0.0545 + WW / 2)             # колесо снаружи хэнгера
        parts.append(cyl(f'wheel_{sx}_{sy}', WR, WW, (x0 + sx * 0.002, yc, AXLE_Z), 'y', 'Wheel', 40, 0.0055))
        parts.append(cyl(f'hub_{sx}_{sy}', 0.0165, WW + 0.0006, (x0 + sx * 0.002, yc, AXLE_Z), 'y', 'Hub', 28))
        parts.append(cyl(f'bearing_{sx}_{sy}', 0.0105, WW + 0.0016, (x0 + sx * 0.002, yc, AXLE_Z), 'y', 'Metal', 20))
        parts.append(cyl(f'nutA_{sx}_{sy}', 0.0075, 0.007, (x0 + sx * 0.002, sy * (0.0545 + WW + 0.0045), AXLE_Z), 'y', 'Metal', 6))
truck(1); truck(-1)

# ---------- шейдинг ----------
bpy.ops.object.select_all(action='DESELECT')
for o in parts:
    o.select_set(True)
bpy.context.view_layer.objects.active = parts[0]
try: bpy.ops.object.shade_auto_smooth(angle=math.radians(42))
except Exception: bpy.ops.object.shade_smooth()
bpy.ops.export_scene.gltf(filepath=os.path.join(out, 'skateboard.glb'), export_format='GLB', use_selection=True)
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out, 'skateboard.blend'))

# ---------- дамп меша для хоста (оси хоста: x вправо = −Y, y вверх = Z, z назад = −X) ----------
dg = bpy.context.evaluated_depsgraph_get()
buckets = {i: {} for i in range(len(MATS))}   # материал → {ключ вершины: индекс}
data = {i: ([], []) for i in range(len(MATS))}
zmin, zmax = 1e9, -1e9
for ob in parts:
    ev = ob.evaluated_get(dg); me = ev.to_mesh(); me.calc_loop_triangles(); cn = me.corner_normals
    mw = ob.matrix_world; mn = mw.to_3x3().inverted_safe().transposed()
    for tri in me.loop_triangles:
        mi = me.polygons[tri.polygon_index].material_index
        for l in tri.loops:
            p = mw @ me.vertices[me.loops[l].vertex_index].co; n = (mn @ cn[l].vector).normalized()
            zmin = min(zmin, p.z); zmax = max(zmax, p.z)
            P = (-p.y, p.z, -p.x); N = (-n.y, n.z, -n.x)
            key = tuple(round(v, 5) for v in P + N)
            if key not in buckets[mi]:
                buckets[mi][key] = len(data[mi][0]) // 6; data[mi][0].extend(P + N)
            data[mi][1].append(buckets[mi][key])
    ev.to_mesh_clear()
tri_total = sum(len(i) // 3 for _, i in data.values())
ok = all(len(v) // 6 < 65535 for v, _ in data.values())
with open(os.path.join(out, 'board_mesh.hpp'), 'w', encoding='utf-8') as f:
    f.write('#pragma once\n// Сгенерировано gen_board.py — не править руками. Меш доски в осях хоста (x вправо, y вверх, z назад), pivot — центр верха деки.\n')
    f.write('// Вершина: 3 float позиция + 3 float нормаль. Низ колёс на y = %.4f.\n#include <cstdint>\nnamespace mevr {\nstruct BoardMeshPart { const float* v; unsigned nv; const uint16_t* i; unsigned ni; float color[3]; };\n' % zmin)
    parts_out = []
    for mi, (n, c, r, m) in enumerate(MATS):
        v, ix = data[mi]
        if not ix: continue
        f.write('inline const float kBoardV%d[] = {%s};\ninline const uint16_t kBoardI%d[] = {%s};\n' % (mi, ','.join('%.5g' % x for x in v), mi, ','.join(str(x) for x in ix)))
        parts_out.append('{kBoardV%d, %d, kBoardI%d, %d, {%.3f, %.3f, %.3f}}' % (mi, len(v) // 6, mi, len(ix), c[0], c[1], c[2]))
    f.write('inline const BoardMeshPart kBoardParts[] = {%s};\ninline constexpr int kBoardPartCount = %d;\ninline constexpr float kBoardWheelBottom = %.4f;\n}  // namespace mevr\n' % (',\n    '.join(parts_out), len(parts_out), zmin))
print(f'BOARD objects={len(parts)} tris={tri_total} indexable={ok} zmin={zmin:.4f} zmax={zmax:.4f}')

# ---------- рендеры ----------
if '--render' in argv:
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else 'CYCLES'
    sc.render.resolution_x, sc.render.resolution_y = 960, 540
    sc.view_settings.view_transform = 'Standard'
    sc.world = sc.world or bpy.data.worlds.new('w'); sc.world.use_nodes = True; sc.world.node_tree.nodes['Background'].inputs[0].default_value = (0.78, 0.80, 0.84, 1)
    ld = bpy.data.lights.new('s', 'SUN'); ld.energy = 3.5; lo = bpy.data.objects.new('s', ld); lo.rotation_euler = (math.radians(50), 0, math.radians(35)); sc.collection.objects.link(lo)
    ld2 = bpy.data.lights.new('f', 'SUN'); ld2.energy = 1.2; lo2 = bpy.data.objects.new('f', ld2); lo2.rotation_euler = (math.radians(120), 0, math.radians(-120)); sc.collection.objects.link(lo2)
    cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera = cam
    for name, loc in (('persp', (1.0, -1.15, 0.55)), ('side', (0.0, -1.6, -0.01)), ('under', (0.9, -1.0, -0.65)), ('front', (1.6, 0.0, -0.02))):
        cam.location = loc; d = Vector((0, 0, -0.025)) - cam.location
        cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
        sc.render.filepath = os.path.join(out, f'render_{name}.png'); bpy.ops.render.render(write_still=True)

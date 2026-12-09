"""Author original cosmetic Bow meshes and bind the grip on a physical project copy."""
import json
import math
import os
import sys
from pathlib import Path
import unreal as ue

sys.path.insert(0, str(Path(__file__).parent))
from ConfigureBowBasicShot import guard
from ConfigureBowEquipment import ACTOR
from ConfigureCommonLocomotionPack import ASSETS, load, prop, require, save, sample_pose, get_position

DEST = "/Game/Assets/Weapons/Bow/"
BOW = DEST + "SM_AstralCrescent"
ARROW = DEST + "SM_AstralBolt"
ALLOY = DEST + "M_AstralCrescent"
GLOW = "/Game/Effects/Bow/M_BowShotGlow"
AIM = "/Game/LocalRPGAnimations/Bow/Aim/A_BowFocusHold"


class Facets:
    """Flat-shaded triangles with a palette coordinate in UV0."""
    def __init__(self):
        self.vertices = []
        self.faces = []

    def solid(self, vertices, faces, band):
        offset = len(self.vertices)
        self.vertices.extend(vertices)
        center = ue.Vector(*(sum(point[k] for point in vertices)/len(vertices) for k in range(3)))
        for face in faces:
            for i in range(1, len(face)-1):
                triangle = (face[0], face[i], face[i+1])
                a, b, c = (ue.Vector(*vertices[k]) for k in triangle)
                if (b-a).cross(c-a).dot(a-center) < 0:
                    triangle = tuple(reversed(triangle))
                self.faces.append((tuple(offset+k for k in triangle), band))

    def panel(self, outline, thickness, band):
        n = len(outline)
        verts = [(x,y,z) for y in (-thickness, thickness) for x,z in outline]
        faces = [tuple(range(n)), tuple(reversed(range(n, 2*n)))]
        faces += [((i+1)%n, i, i+n, (i+1)%n+n) for i in range(n)]
        self.solid(verts, faces, band)

    def crystal(self, a, b, mid, axis1, axis2, band, sides=6):
        ring = []
        for i in range(sides):
            angle = i*2*math.pi/sides
            ring.append(tuple(mid[k] + math.cos(angle)*axis1[k] + math.sin(angle)*axis2[k] for k in range(3)))
        vertices = [a, *ring, b]
        faces = [(0, 1+i, 1+(i+1)%sides) for i in range(sides)]
        faces += [(sides+1, 1+(i+1)%sides, 1+i) for i in range(sides)]
        self.solid(vertices, faces, band)

    def write(self, path):
        lines = [f"v {x:.5f} {y:.5f} {z:.5f}" for x,y,z in self.vertices]
        for i, (indices, (u,v)) in enumerate(self.faces):
            a,b,c = [ue.Vector(*self.vertices[k]) for k in indices]
            normal = (b-a).cross(c-a)
            length = normal.length()
            require(length > .0001, "Degenerate art face")
            normal = normal/length
            lines.extend((f"vn {normal.x} {normal.y} {normal.z}", f"vt {u} {v}", f"vt {u+.002} {v}", f"vt {u} {v+.002}"))
            lines.append("f "+" ".join(f"{k+1}/{3*i+j+1}/{i+1}" for j,k in enumerate(indices)))
        path.write_text("\n".join(lines)+"\n", encoding="ascii")


def crescent():
    art = Facets()
    blue, gold, luminous = (.04,.94), (.95,.94), (.12,.06)
    art.crystal((0,0,-10),(0,0,10),(0,0,0),(0,1.9,0),(2.3,0,0),blue,8)
    for sign in (-1,1):
        def panel(points, depth, band):
            poly = [(x,sign*z) for x,z in points]
            art.panel(poly if sign > 0 else list(reversed(poly)), depth, band)
        panel([(-2,6),(2,5),(6,12),(2,15),(-3,11)], 2.4, gold)
        panel([(-2,11),(4,9),(10,17),(10,24),(5,19)], 2.0, blue)
        panel([(8,17),(14,21),(16,33),(12,29)], 1.45, gold)
        panel([(9,21),(13,26),(11,38),(5,44),(8,33)], 1.6, blue)
        panel([(5,39),(8,38),(4,47),(-4,54)], 1.0, gold)
        art.crystal((1,0,sign*17),(5,0,sign*32),(5,0,sign*25),(2.4,0,0),(0,1.6,0),luminous)
        art.crystal((-4,0,sign*43),(-9,0,sign*57),(-6,0,sign*49),(1.9,0,0),(0,1.3,0),luminous)
    return art


def bolt():
    art = Facets()
    tint = (.12,.08)
    art.crystal((-18,0,0),(22,0,0),(6,0,0),(0,2.7,0),(0,0,2.7),tint)
    for i in range(3):
        phi = 2*math.pi*i/3
        y,z = math.cos(phi),math.sin(phi)
        art.crystal((-20,3.6*y,3.6*z),(0,.8*y,.8*z),(-12,3*y,3*z),
                    (0,1.1*y,1.1*z),(0,-.7*z,.7*y),tint,4)
    return art


def palette_material():
    tools = ue.AssetToolsHelpers.get_asset_tools()
    asset = tools.create_asset(ALLOY.rsplit("/",1)[1], DEST.rstrip("/"), ue.Material, ue.MaterialFactoryNew())
    require(asset is not None, "Cannot create crescent material")
    edit = ue.MaterialEditingLibrary
    def expr(cls,x,y):
        return edit.create_material_expression(asset,cls,x,y)
    def connect(a,b,pin):
        require(edit.connect_material_expressions(a,"",b,pin), "Material connection "+pin)
    def color(rgb,x,y):
        node = expr(ue.MaterialExpressionConstant3Vector,x,y)
        node.set_editor_property("constant",ue.LinearColor(*rgb,1))
        return node
    uv = expr(ue.MaterialExpressionTextureCoordinate,-700,100)
    masks = []
    for channel in ("r","g"):
        node = expr(ue.MaterialExpressionComponentMask,-500,100+160*len(masks))
        for c in ("r","g","b","a"):
            node.set_editor_property(c,c==channel)
        connect(uv,node,"")
        masks.append(node)
    lerp = expr(ue.MaterialExpressionLinearInterpolate,-180,-80)
    connect(color((.018,.11,.16),-500,-200),lerp,"A")
    connect(color((.68,.32,.075),-500,-80),lerp,"B")
    connect(masks[0],lerp,"Alpha")
    require(edit.connect_material_property(lerp,"",ue.MaterialProperty.MP_BASE_COLOR),"Base color")
    # The OBJ importer flips V. High V in the rendered UV lights the orbiting facets.
    glow = expr(ue.MaterialExpressionMultiply,-170,200)
    connect(masks[1],glow,"A")
    connect(color((.04,.77,1.35),-480,400),glow,"B")
    require(edit.connect_material_property(glow,"",ue.MaterialProperty.MP_EMISSIVE_COLOR),"Inlay glow")
    for value,output,y in ((.65,ue.MaterialProperty.MP_METALLIC,520),(.34,ue.MaterialProperty.MP_ROUGHNESS,640)):
        node = expr(ue.MaterialExpressionConstant,-160,y)
        node.set_editor_property("r",value)
        require(edit.connect_material_property(node,"",output),"Alloy finish")
    edit.recompile_material(asset)
    save(asset)
    return asset


def import_mesh(path, facets, material, refresh=False):
    name = path.rsplit("/",1)[1]
    src = Path(os.environ["RPG_BOW_PRIVATE_ROOT"])/"Saved"/(name+".obj")
    src.parent.mkdir(exist_ok=True)
    facets.write(src)
    task = ue.AssetImportTask()
    options = ue.FbxImportUI()
    for key,value in {"import_mesh":True,"import_as_skeletal":False,"import_materials":False,
                      "import_textures":False,"mesh_type_to_import":ue.FBXImportType.FBXIT_STATIC_MESH}.items():
        options.set_editor_property(key,value)
    prop(options,"static_mesh_import_data").set_editor_property("auto_generate_collision",False)
    for key,value in {"filename":str(src),"destination_path":DEST.rstrip("/"),"destination_name":name,
                      "automated":True,"replace_existing":refresh,"save":False,"options":options}.items():
        task.set_editor_property(key,value)
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset=load(path)
    asset.set_material(0,material)
    save(asset)


def grip():
    # Midpoint of the curled left middle finger and knuckle in the evaluated Manny pose.
    pose = sample_pose(load(AIM), 0.)
    palm = (get_position(pose,"middle_01_l")+get_position(pose,"middle_03_l"))*.5
    hand = ue.AnimPoseExtensions.get_bone_pose(pose,"hand_l",ue.AnimPoseSpaces.WORLD)
    center = ue.MathLibrary.inverse_transform_location(hand,palm)
    # Manny faces +Y in mesh space. The crescent lies in the forward / up plane.
    rotation = ue.MathLibrary.inverse_transform_rotation(hand,ue.Rotator(yaw=90.))
    return ue.Transform(location=center,rotation=rotation)


def verify():
    bp = load(ACTOR)
    actor = ue.get_default_object(bp.generated_class())
    component = prop(actor,"weapon_mesh")
    require(prop(component,"static_mesh")==load(BOW) and str(prop(actor,"drawn_presentation_socket"))=="hand_l",
            "Bow grip binding")
    require(component.get_collision_enabled()==ue.CollisionEnabled.NO_COLLISION,"Bow prop collision")
    require(load(BOW).get_material(0)==load(ALLOY) and load(ARROW).get_material(0)==load(GLOW),"Palette binding")
    delta = (prop(actor,"drawn_presentation_offset").translation-grip().translation).length()
    require(delta < .01,"Grip center mismatch")
    bow_bounds = load(BOW).get_bounding_box()
    bolt_bounds = load(ARROW).get_bounding_box()
    bow_size = bow_bounds.max - bow_bounds.min
    bolt_size = bolt_bounds.max - bolt_bounds.min
    require(bow_size.z > bow_size.x > bow_size.y > 0, "Bow must stand upright at the grip")
    require(bolt_size.x > max(bolt_size.y, bolt_size.z) > 0, "Bolt must point along local X")
    offset = prop(actor, "drawn_presentation_offset")
    clips = (AIM, "/Game/LocalRPGAnimations/Bow/A_BowIdle",
             "/Game/LocalRPGAnimations/Bow/Attack/A_BowBasicShot",
             "/Game/LocalRPGAnimations/Bow/Skills/RapidShot/A_BowRapidShot",
             "/Game/LocalRPGAnimations/Bow/Skills/PiercingShot/A_BowPiercingShot")
    deviations = {}
    for path in clips:
        sequence = load(path)
        distances = []
        for frame in range(21):
            pose = sample_pose(sequence, sequence.get_play_length()*frame/20)
            hand = ue.AnimPoseExtensions.get_bone_pose(pose,"hand_l",ue.AnimPoseSpaces.WORLD)
            pivot = ue.MathLibrary.transform_location(hand, offset.translation)
            palm = (get_position(pose,"middle_01_l")+get_position(pose,"middle_03_l"))*.5
            distances.append((pivot-palm).length())
        deviations[path.rsplit("/",1)[1]] = max(distances)
    require(max(deviations.values()) < 4., "Grip lost animated palm contact")
    return dict(bow=BOW,arrow=ARROW,grip_center_error_cm=delta,offset_cm=[offset.translation.x,offset.translation.y,offset.translation.z],
                max_sampled_contact_error_cm=deviations)


def main():
    stage = os.environ.get("RPG_BOW_ART_STAGE","verify")
    if stage=="meshes":
        guard(BOW,ARROW,ALLOY)
        require(not any(ASSETS.does_asset_exist(p) for p in (BOW,ARROW,ALLOY)), "Art already installed")
        import_mesh(BOW,crescent(),palette_material())
        import_mesh(ARROW,bolt(),load(GLOW))
        result=dict(bow=BOW,arrow=ARROW)
    elif stage=="refresh":
        guard(BOW,ARROW)
        import_mesh(BOW,crescent(),load(ALLOY),True)
        import_mesh(ARROW,bolt(),load(GLOW),True)
        result=verify()
    elif stage=="bind":
        guard(ACTOR)
        bp=load(ACTOR)
        actor=ue.get_default_object(bp.generated_class())
        prop(actor,"weapon_mesh").set_static_mesh(load(BOW))
        actor.set_editor_property("drawn_presentation_offset",grip())
        save(bp)
        result=verify()
    elif stage=="verify":
        result=verify()
    else:
        raise ValueError(stage)
    if os.environ.get("RPG_BOW_ART_PROOF"):
        Path(os.environ["RPG_BOW_ART_PROOF"]).write_text(json.dumps(result,indent=2),encoding="utf-8")

if __name__=="__main__":
    main()

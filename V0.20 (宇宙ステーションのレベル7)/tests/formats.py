"""Deterministic 3D and texture fixtures for the Linux development builds."""
import base64
import ctypes
import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
import zlib


def words(*values):
    return struct.pack("<" + "I" * len(values), *values)


def png(color):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind+data))
    header = struct.pack(">IIBBBBB", 2, 2, 8, 6, 0, 0, 0)
    rows = (b"\0" + bytes([*color,255])*2)*2
    return (bytes.fromhex("89504e470d0a1a0a") + chunk(b"IHDR", header) +
            chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def dds(fourcc, data, width=4, height=4, dxgi=None):
    header = words(124,0x81007,height,width,len(data),0,1) + bytes(44)
    pf = words(32,4) + fourcc + bytes(20)
    ext = b"" if dxgi is None else words(dxgi,3,0,1,0)
    return b"DDS " + header + pf + words(4096,0,0,0,0) + ext + data


def ktx():
    header = bytes.fromhex("ab4b5458203131bb0d0a1a0a")
    fields = words(0x04030201, 0x1401,1,0x1908,0x8058,0x1908,2,2,0,0,1,1,0)
    return header + fields + words(16) + bytes([0,255,0,255])*4


def ktx2():
    header = bytes.fromhex("ab4b5458203230bb0d0a1a0a")
    # Uncompressed R8G8B8A8_UNORM with a basic RGBSDA data format descriptor.
    dfd = words(92,0,2+(88<<16),0x10101,0,4,0)
    for i,channel in enumerate((0,1,2,15)):
        dfd += words(8*i+(7<<16)+(channel<<24),0,0,255)
    fields = words(37,1,2,2,0,0,1,1,0,104,len(dfd),0,0,0,0,0,0)
    level = struct.pack("<3Q",104+len(dfd),16,16)
    return header + fields + level + dfd + bytes([255,0,0,255])*4


def gltf(root, mode):
    # Two mesh instances with independent textures under a shared parent.
    geom = struct.pack("<12f8f6H", -.95,-1,0, .95,-1,0, .95,1,0, -.95,1,0,
                       0,1, 1,1, 1,0, 0,0, 0,1,2,0,2,3)
    scene = dict(asset={"version":"2.0"}, scene=0, scenes=[{"nodes":[0]}],
                 nodes=[{"children":[1,2]}, {"mesh":0,"translation":[-1,0,0]},
                        {"mesh":1,"translation":[1,0,0]}],
                 meshes=[], images=[], textures=[], materials=[],
                 bufferViews=[dict(buffer=0,byteOffset=start,byteLength=size)
                              for start,size in [(0,48),(48,32),(80,12)]],
                 accessors=[dict(bufferView=0,componentType=5126,count=4,type="VEC3",
                                 min=[-.95,-1,0],max=[.95,1,0]),
                            dict(bufferView=1,componentType=5126,count=4,type="VEC2"),
                            dict(bufferView=2,componentType=5123,count=6,type="SCALAR")])
    for i, filename in enumerate(["red.png","green.png"]):
        scene["meshes"].append({"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},
                                               "indices":2,"material":i}]})
        scene["textures"].append({"source":i})
        scene["materials"].append({"pbrMetallicRoughness":{"baseColorTexture":{"index":i}}})
        img = (root/filename).read_bytes()
        if mode == "glb":
            scene["images"].append({"bufferView":len(scene["bufferViews"]),"mimeType":"image/png"})
            scene["bufferViews"].append(dict(buffer=0,byteOffset=len(geom),byteLength=len(img)))
            geom += img + bytes((-len(img)) % 4)
        elif mode == "inline":
            scene["images"].append({"uri":"data:image/png;base64,"+base64.b64encode(img).decode()})
        else:
            scene["images"].append({"uri":filename})
    scene["buffers"] = [{"byteLength":len(geom)}]
    if mode == "glb":
        payload = json.dumps(scene).encode()
        payload += b" " * ((-len(payload))%4)
        data = words(len(payload)) + b"JSON" + payload + words(len(geom)) + b"BIN\0" + geom
        path = root/"packed.glb"
        path.write_bytes(b"glTF" + words(2,12+len(data)) + data)
    else:
        if mode == "inline":
            scene["buffers"][0]["uri"] = "data:application/octet-stream;base64,"+base64.b64encode(geom).decode()
        else:
            scene["buffers"][0]["uri"] = "mesh.bin"
            (root/"mesh.bin").write_bytes(geom)
        path = root/(mode+".gltf")
        path.write_text(json.dumps(scene))
    return path


def obj(root):
    parts=["mtllib palette.mtl","vt 0 0","vt 1 0","vt 1 1","vt 0 1"]
    for name,left,right in [("red",-2,0),("green",0,2)]:
        parts += [f"v {left} -1 0",f"v {right} -1 0",f"v {right} 1 0",f"v {left} 1 0",
                  "usemtl "+name,"f -4/1 -3/2 -2/3 -1/4"]
    path = root/"palette.obj"
    path.write_text("\n".join(parts))
    (root/"palette.mtl").write_text("newmtl red\nmap_Kd red.png\nnewmtl green\nmap_Kd -clamp on green.png\n")
    return path


def shapes(root):
    # Position-only fixtures exercise importers that have no attached image.
    (root/"triangle.ply").write_text(
        "ply\nformat ascii 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\n"
        "element face 1\nproperty list uchar int vertex_indices\nend_header\n-1 -1 0\n1 -1 0\n0 1 0\n3 0 1 2\n")
    (root/"triangle.stl").write_bytes(bytes(80)+words(1)+struct.pack("<12fH",0,0,0,-1,-1,0,1,-1,0,0,1,0,0))
    (root/"triangle.dae").write_text("""<COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1">
<asset><up_axis>Y_UP</up_axis></asset><library_geometries><geometry id="g"><mesh>
<source id="p"><float_array id="a" count="9">-1 -1 0 1 -1 0 0 1 0</float_array>
<technique_common><accessor source="#a" count="3" stride="3">
<param name="X" type="float"/><param name="Y" type="float"/><param name="Z" type="float"/>
</accessor></technique_common></source>
<vertices id="v"><input semantic="POSITION" source="#p"/></vertices>
<triangles count="1"><input semantic="VERTEX" source="#v" offset="0"/><p>0 1 2</p></triangles>
</mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene id="s"><node><instance_geometry url="#g"/></node></visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#s"/></scene></COLLADA>""")

    def chunk(tag, payload):
        return struct.pack("<HI",tag,len(payload)+6)+payload
    vertices = chunk(0x4110,struct.pack("<H9f",3,-1,0,-1, 1,0,-1, 0,0,1))
    faces = chunk(0x4120,struct.pack("<5H",1,0,1,2,0))
    mesh = chunk(0x4000,b"plane\0"+chunk(0x4100,vertices+faces))
    (root/"triangle.3ds").write_bytes(chunk(0x4d4d,chunk(0x3d3d,mesh)))


def run():
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"Compilations"))
    import BlueEngine as be
    gl = ctypes.CDLL("libGL.so.1")

    def pixel(x,y=60):
        rgba = (ctypes.c_ubyte*4)()
        gl.glReadPixels(x,y,1,1,0x1908,0x1401,rgba)
        assert gl.glGetError()==0
        return tuple(rgba[:3])

    be.setFPS(0)
    be.start(160,120,"3D formats")
    be.setLighting(False)  # Reference colors for texture and geometry tests.
    try:
        with TemporaryDirectory() as tmp:
            root=Path(tmp)
            red, green = (255,0,0), (0,255,0)
            (root/"red.png").write_bytes(png(red))
            (root/"green.png").write_bytes(png(green))
            for path in [obj(root),gltf(root,"external"),gltf(root,"inline"),gltf(root,"glb")]:
                for override in (False,True):
                    m=be.loadModel(obj=str(path),texture=str(root/"green.png") if override else "")
                    m.render()
                    left,right=pixel(60),pixel(100)
                    assert left==(green if override else red) and right==green,(path,override,left,right)
                    be.flip()
                    m.unload()
                    m.unload()
                print("MATERIALS_OK",path.name)
            shapes(root)
            for ext in ("stl","ply","dae","3ds"):
                m=be.loadModel(str(root/("triangle."+ext)))
                m.render()
                assert max(pixel(80))>0,ext
                be.flip()
                m.unload()
                print("MESH_OK",ext)
            samples=[
                ("sample.webp",base64.b64decode("UklGRh4AAABXRUJQVlA4TBEAAAAvA8AAAAdQoMIXpP+BiOh/AAA="),(240,64,32)),
                ("flat.hdr",b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 1\n"+bytes([128,0,0,129]),red),
                ("packed.hdr",b"#?RGBE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X 8\n"+
                    bytes([2,2,0,8,136,0,136,128,136,0,136,129]),green),
                ("sample.ktx",ktx(),green), ("sample.ktx2",ktx2(),red),
                ("bc1.dds",dds(b"DXT1",struct.pack("<HHI",0xf800,0,0),3,2),red),
                ("bc3.dds",dds(b"DXT5",bytes([255,0])+bytes(6)+struct.pack("<HHI",0x07e0,0,0)),green),
                ("rgba.dds",dds(b"DX10",bytes([255,0,0,255])*16,dxgi=28),red)]
            for name,data,expected in samples:
                path=root/name
                path.write_bytes(data)
                plane=be.loadModel(texture=str(path))
                plane.render()
                assert pixel(80)==expected,(name,pixel(80))
                hud=be.loadHud(str(path))
                hud.render(pos=(4,4),size=(16,16))
                assert pixel(12,108)==expected,name
                be.flip()
                plane.unload()
                hud.unload()
                path.write_bytes(data[:len(data)//2])
                try:
                    be.loadHud(str(path))
                except RuntimeError:
                    pass
                else:
                    raise AssertionError("Truncated texture accepted: "+name)
                print("TEXTURE_OK",name)
            assert "PIL" not in sys.modules and "numpy" not in sys.modules
            print("FORMATS_OK",sys.version.split()[0])
    finally:
        be.quit()


if __name__=="__main__":
    run()

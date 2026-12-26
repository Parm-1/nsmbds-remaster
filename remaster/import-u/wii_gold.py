"""Bake the supplied Wii obj_coin mesh at the four DS BG2 poses."""
import numpy as np
from PIL import Image
from wii_goomba.wii_model import decode_texture, polygons


def geometry(model):
    mesh, = model["meshes"]
    if mesh["matrix"] != 0 or mesh["vcd"] != 0x2600 or len(model["matrices"]) != 1:
        raise ValueError("Unexpected fixed-matrix coin layout")
    vertices, faces = polygons(model, mesh)
    pts = [np.array(v[0]) for v in vertices]
    nrms = [np.array(v[1]) for v in vertices]
    # Round out the sixteen-sided rim. Split circumferential edges on
    # both incident faces, preserving depth, ring radius and hard normals.
    axes = np.max(np.abs(pts),axis=0)[:2]
    for _ in range(2):
        halves = {}
        result = []
        for face in faces:
            ring = []
            for k,a in enumerate(face):
                b = face[(k+1)%3]
                ring.append(a)
                key = tuple(sorted((a,b)))
                if key not in halves:
                    pa,pb = pts[a][:2]/axes,pts[b][:2]/axes
                    ra,rb = np.linalg.norm(pa),np.linalg.norm(pb)
                    halves[key] = None
                    if min(ra,rb)<.60:
                        continue
                    cosine = pa @ pb / (ra*rb)
                    if not .91 < cosine < .999:
                        continue
                    p = (pts[a]+pts[b])*.5
                    p[:2] *= (.5*(ra+rb))/np.linalg.norm(p[:2]/axes)
                    halves[key] = len(pts)
                    pts.append(p)
                    nrms.append((nrms[a]+nrms[b])*.5)
                if halves[key] is not None:
                    ring.append(halves[key])
            if len(ring)==3:
                result.append(face)
            else:
                center = len(pts)
                pts.append(np.mean([pts[v] for v in ring],axis=0))
                nrms.append(np.mean([nrms[v] for v in ring],axis=0))
                for i,v in enumerate(ring):
                    result.append((v,ring[i-1],center))
        faces = result
    return np.array(pts),np.array(nrms),faces


def surface(points, normals, faces, angle, width, center):
    # Orthographic supersampling. Keep both faces so bevels occlude the inset.
    scale = 18
    dim = 16*scale
    s, c = np.sin(np.radians(angle)), np.cos(np.radians(angle))
    turn = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])
    xyz = points @ turn
    nrm = normals @ turn
    xyz[:,0] = scale*(center + width*xyz[:,0]/np.ptp(xyz[:,0]))
    xyz[:,1] = scale*(8 - 16*xyz[:,1]/np.ptp(xyz[:,1]))
    zbuffer = np.full((dim, dim), -np.inf)
    field = np.zeros((dim, dim, 3))
    for face in faces:
        a,b,c = xyz[list(face)]
        u,v = b-a,c-a
        det = u[0]*v[1]-u[1]*v[0]
        if abs(det) < 1e-8:
            continue
        lo = np.maximum(0,np.floor(np.minimum(np.minimum(a,b),c)[:2]).astype(int))
        hi = np.minimum(dim,np.ceil(np.maximum(np.maximum(a,b),c)[:2]).astype(int))
        yy,xx = np.mgrid[lo[1]:hi[1],lo[0]:hi[0]]
        dx,dy = xx+.5-a[0], yy+.5-a[1]
        p,q = (dx*v[1]-dy*v[0])/det, (dy*u[0]-dx*u[1])/det
        z = a[2]+p*u[2]+q*v[2]
        take = (p>=-1e-8)&(q>=-1e-8)&(p+q<=1+1e-8)&(z>zbuffer[yy,xx])
        at = yy[take],xx[take]
        zbuffer[at] = z[take]
        field[at] = np.stack((1-p[take]-q[take],p[take],q[take]),1) @ nrm[list(face)]
    valid = np.isfinite(zbuffer)
    n = field[valid]
    n /= np.maximum(1e-8,np.linalg.norm(n,axis=1,keepdims=True))
    return valid, n, zbuffer[valid]


def sample(tex, uv):
    xy = np.clip(uv*len(tex)-.5,0,len(tex)-1.0001)
    x,y = xy.astype(int).T
    a,b = xy.T-[x,y]
    return (1-b)*((1-a)*tex[y,x]+a*tex[y,x+1])+b*((1-a)*tex[y+1,x]+a*tex[y+1,x+1])


def convert(scene, output):
    model = next(m for m in scene["models"] if m["name"]=="obj_coin")
    textures = {t["name"]:t for t in scene["textures"]}
    mesh = geometry(model)
    if len(mesh[0]) == 0 or len(mesh[2]) == 0:
        raise ValueError("Empty Wii coin geometry")
    gold = np.asarray(decode_texture(textures["obj_coin"]))[:,:,1]/255.
    lm = textures["lm_01mo"]
    if gold.shape != (32,32) or (lm["width"],lm["height"],lm["format"]) != (32,32,1):
        raise ValueError("Unexpected Wii gold or I8 light map")
    light = np.array(lm["data"][:1024]).reshape(8,4,4,8).transpose(0,2,1,3).reshape(32,32)/255.
    # Ramp sampled from the DS gold, from the darkest rim through the highlight.
    palette = np.array([(113,81,0),(162,113,0),(211,162,16),(251,211,32),
                        (251,227,105),(251,243,178),(251,251,251)])
    sheet = Image.new("RGBA",(96,384))
    for row,(angle,width,center) in enumerate([(0,14,8),(40,11,7.5),(-33,12,8),(90,4,8)]):
        inside,n,z = surface(*mesh,angle,width,center)
        uv = .5+n[:,:2]*[.5,-.5]
        g = sample(gold,.5+.95*(uv-.5))
        l = sample(light,uv)
        # Keep the DS highlight sweeping across the face. Surface normals
        # supply the bevels, with a softer arcing reflection over the field.
        y,x = np.nonzero(inside)
        x = (x+.5-18*center)/(width*9)
        y = (y+.5-144)/144
        shine = np.exp(-((x+.36+.24*y)/.35)**2-((y+.48)/.34)**2)
        tone = .30*g+.28*l+.24*(n@[-.55,.65,.55])+(.066,.045,.046,.014)[row]-.17*y-.06*x+(.265,.18,.095,.21)[row]*shine
        # The recessed vertical slot catches the pale DS gold.
        s, c = np.sin(np.radians(angle)), np.cos(np.radians(angle))
        projected = x*np.ptp(mesh[0] @ [c,0,s])*.5
        local_z = z*c+projected*s
        local_x = projected*c-z*s
        radius = np.hypot(local_x/6,y)
        inset = np.clip((.83-local_z)/.42,0,1)
        # Depth alone also selects the sidewall when the coin turns.
        # The inset is entirely inside the central half of the face.
        inset *= (radius < .5)
        tone = tone*(1-inset)+inset*(.82-.16*y)
        tone -= .095*np.maximum(x,0)*np.clip((radius-.95)*20,0,1)
        rgb = np.stack([np.interp(tone,[.06,.25,.46,.62,.75,.86,.95],channel)
                        for channel in palette.T],axis=1)
        frame = np.zeros((*inside.shape,4),np.uint8)
        frame[inside,:3] = np.rint(rgb)
        frame[inside,3] = 255
        sheet.paste(Image.fromarray(frame).resize((96,96),Image.Resampling.LANCZOS),(0,row*96))
    sheet.save(output/"wii-gold.png")


def star_reflection(scene, output):
    """Keep the original Wii Star Coin reflection map in texture space."""
    texture = next(t for t in scene["textures"] if t["name"] == "star_coinA_body")
    if (texture["width"], texture["height"], texture["format"]) != (32, 32, 14):
        raise ValueError("Unexpected Wii Star Coin body texture")
    decode_texture(texture).convert("RGB").save(output / "wii-star-gold.png")

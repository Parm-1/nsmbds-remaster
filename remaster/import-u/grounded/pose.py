"""Fit the rigid parts of the local Wii nokonokoA model to the DS walk cycle."""
import json
from pathlib import Path
import sys
import numpy as np

# The 16 native walking cels have two weight transfers per cycle.
# In the 16x32 OBJ slot the crown is 2–4 px down. Rear and front shoes
# separate most at cel 4, cross at 8 and overlap in perspective at 12.
CROWN = [4,4,3,3,2,2,3,3,4,4,3,2,2,2,3,3,2,2,2,2,2]
NEAR = [10,11,11.7,12,12,12,11.7,10.5,9,8.5,8,7.7,7.5,7.5,8,9,10,11,9,10.5,11]
FAR = [8,7,5.7,5,4.6,4.7,5,6,7.5,9,10,11,11,11.5,11,10,6,5,7,5,5]
# Height of the sole above the floor in screen pixels, zero during support.
LIFT = [0,0,.6,1,1.2,.7,0,0,0,.3,.8,1,1.3,.9,.5,0,0,0,1,2,1]


# At three DS ticks per cel and roughly half a pixel of travel per tick,
# a planted shoe moves back about 1.5 local pixels between support cels.
# The other shoe lifts and returns forward before taking the next step.
DS_STEP = (3.55, 4.90, 6.25, 7.60, 8.95, 10.30, 11.65, 13.00,
           12.83, 12.15, 10.78, 9.05, 7.23, 5.51, 4.14, 3.48)
DS_LIFT = (0, 0, 0, 0, 0, 0, 0, 0, .48, 1.13, 1.65, 1.87,
           1.79, 1.41, .88, .38)
# Crown heights follow the measured DS sequence with a softer transfer.
DS_CROWN = (4.05, 3.72, 3.22, 2.68, 2.28, 2.42, 2.94, 3.51,
            3.94, 3.69, 3.13, 2.59, 2.24, 2.45, 2.94, 3.50)


def midpoint(p):
    return (p.max(0)+p.min(0))*.5


def camera(angle):
    s,c=np.sin(angle),np.cos(angle)
    return np.array([[c,0,s],[0,1,0],[-s,0,c]])


def ground(mesh, ds=False):
    ids=np.array(mesh['boneIds'])
    if set(ids)!=set(range(9)):
        raise ValueError('Unexpected Koopa skeleton')
    poses=mesh['poses']
    result=[]
    # Map the side-on orthographic view into SingleDeck's model camera.
    eye=np.array([.4,.28,1.])
    eye/=np.linalg.norm(eye)
    right=np.cross([0,1,0],eye)
    right/=np.linalg.norm(right)
    basis=np.array([right,np.cross(eye,right),eye])
    for start in (0,16):
        cels = (*range(16), 18, 19, 20) if ds else range(21)
        for i in cels:
            # Keep 16/17 for older players. The three extra poses follow
            # the observed side, quarter and frontal DS steps on the beat.
            index=i if i<16 else 0
            src=poses[start+index]
            angle=.96 if i<16 else (.50,0.,.78,.22,0.)[i-16]
            if ds:
                angle=1.05 if i<16 else (.81,.37,.10)[i-18]
            view=camera(angle)
            v=np.array(src['positions'])@view
            n=np.array(src['normals'])@view
            # Stable body scale. Keep the authored arm swing, with the
            # shell centered on the same hip through the stride.
            neutral=poses[start+2]
            body=(ids==8)|(ids==0)
            v[body]=np.array(neutral['positions'])[body]@view
            n[body]=np.array(neutral['normals'])[body]@view
            v[:,0]*=.82
            if ds:
                # Restore the Wii head-to-shell width ratio in side view.
                # Keep the original ankle and hip paths inside the OBJ.
                v[body,0]*=.92/.82
                n[body,0]/=.92
            v[:,0]+= (9.1 if i<16 else 8.)-midpoint(v[ids==8])[0]
            crown=DS_CROWN[i] if ds and i<16 else CROWN[i]
            if ds:
                v[:,1] += 1.90
            v[:,1]+= (1.5-(crown-2)*.68)
            # Preserve elbow movement but keep the shoulders on the shell.
            for arm,offset in ((1,-1.5),(2,-4.8)):
                group=ids==arm
                rest_x=8.+offset if i<16 else (12. if arm==1 else 4.)
                v[group,0]+=.45*(rest_x-midpoint(v[group])[0])
                v[group,0]+=max(0,.18-v[group,0].min())
                if ds and i<16:
                    # Rotate around the shoulder so the visible wrist
                    # travels farther on the expressive backswing.
                    swing=.25*np.sin((i-8)*np.pi/8)*(1 if arm==1 else -.55)
                    a,b=np.cos(swing),np.sin(swing)
                    rotation=np.array([[a,b],[-b,a]])
                    shoulder=midpoint(v[group][v[group,1]>=v[group,1].max()-1.5])
                    v[group,:2]=(v[group,:2]-shoulder[:2])@rotation+shoulder[:2]
                    n[group,:2]=n[group,:2]@rotation
            head=ids==3
            # Reuse a fixed neck orientation to prevent the animation's
            # large yaw from moving the face sideways between DS cels.
            rest=poses[start+2]
            # The DS drops the horizontal flip as both eyes face forward,
            # while the shoulders and raised foot finish the turn.
            face=camera(-.055) if i>=19 and not ds else view
            v[head]=np.array(rest['positions'])[head]@face
            n[head]=np.array(rest['normals'])[head]@face
            v[head,0]*=.93
            center=6.25 if i<16 else (6.8,8.,6.6,8.,8.)[i-16]
            if ds:
                # Use one head angle per walking direction. The
                # crown and neck move together as the weight transfers.
                center=5.82 if i<16 else (6.48,7.52,8.0)[i-18]
                v[head,0]-=midpoint(v[head])[0]
                v[head,0]*=.96
                v[head,1]*=1.045
                n[head]/=[.93*.96,1.045,1.]
                # The C++ projector centers the framed sprite, uses
                # 94% of the expanded source frame and positions the sole
                # one output texel above the bottom edge.
                # Lower the crown by the removed height less the shoulder
                # lift. The jaw keeps the same contact with the collar.
                crown=32+1.58-(31.875-(crown if i<16 else 2.6))/(.94*.94)
            v[head,0]+=center-midpoint(v[head])[0]
            v[head,1]+=32-crown-v[head,1].max()
            for foot,track,ref in ((5,NEAR,0),(7,FAR,4)):
                shoe=ids==foot
                leg=ids==foot-1
                old=midpoint(v[shoe])
                # Use the flat-contact rotation of each shoe. Reposition
                # the ankle and keep its corresponding hip fixed.
                contact=poses[start+ref]
                v[shoe]=np.array(contact['positions'])[shoe]@view
                n[shoe]=np.array(contact['normals'])[shoe]@view
                v[shoe,0]*=.94
                v[shoe,1]*=1.18
                side=track[i]
                lift=LIFT[i] if (i<8)==(foot==7) else 0
                if ds and i<16:
                    stride=(i+(8 if foot==7 else 0))%16
                    side=DS_STEP[stride]
                    lift=DS_LIFT[stride]
                    if lift:
                        pitch=.18*np.sin((stride-8)*np.pi/4)
                        a,b=np.cos(pitch),np.sin(pitch)
                        rotation=np.array([[a,b],[-b,a]])
                        v[shoe,:2]=v[shoe,:2]@rotation
                        n[shoe,:2]=n[shoe,:2]@rotation
                elif ds:
                    # The pivot retains a planted back shoe as the
                    # other takes a short gathering step.
                    side=((10.7,11.3,11.1) if foot==5 else (7.1,5.9,5.1))[i-18]
                    lift=(.65,1.35,.35)[i-18] if foot==7 else 0
                v[shoe,0]+=side-midpoint(v[shoe])[0]
                v[shoe,1]+=lift-v[shoe,1].min()
                v[shoe,2]+=old[2]-midpoint(v[shoe])[2]
                # Align the shin along the segment joining hip and ankle.
                shin=np.array(contact['positions'])[leg]@view
                n[leg]=np.array(contact['normals'])[leg]@view
                hip=midpoint(v[leg][v[leg,1]>=v[leg,1].max()-1.3])
                hip[1]=9.1-(CROWN[i]-2)*.4
                if ds:
                    hip[1]+=1.15
                hip[0]=9.+(1.7 if foot==5 else -1.7) if i<16 else (11 if foot==5 else 5)
                ankle=midpoint(v[shoe])+np.array([.65,.25,0])
                t=(shin[:,1]-shin[:,1].min())/np.ptp(shin[:,1])
                axis=(1-t[:,None])*ankle+t[:,None]*hip
                shin[:,1]=0
                v[leg]=axis+(shin-midpoint(shin))*.83
            if ds:
                # Keep the animation's effective reach inside the 16px
                # sprite including the manual turn and shoe tracks.
                v[:,0]=np.clip(v[:,0],-.42,16.42)
                n/=np.linalg.norm(n,axis=1,keepdims=True)
            left, right_edge, top = (-.42, 16.42, 34.04) if ds else (0, 16, 32)
            if (v[:,0].min() < left or v[:,0].max() > right_edge or
                v[:,1].min() < 0 or v[:,1].max() > top):
                raise ValueError(f"Pose {i} escapes the DS sprite bounds")
            suffix=str(i) if i<18 else 'turn-'+str(i-18)
            result.append(dict(name=('ds-' if ds else '')+src['name'].split('-')[0]+'-'+suffix,
                texture=src['texture'],positions=(v@basis).tolist(),normals=(n@basis).tolist()))

    mesh['poses']=result


def smooth(vertices,faces):
    # One tangent-plane subdivision on the Wii model. Share geometric
    # normals across UV seams so the two halves of an edge stay joined.
    p,n,uv,b=map(np.array,zip(*vertices))
    _,groups=np.unique(p,axis=0,return_inverse=True)
    normals=np.zeros_like(p)
    np.add.at(normals,groups,n)
    normals/=np.maximum(1e-8,np.linalg.norm(normals,axis=1,keepdims=True))
    normals=normals[groups]
    result=list(vertices)
    mid={}
    def split(a,c):
        key=tuple(sorted((a,c)))
        if key in mid: return mid[key]
        delta=p[c]-p[a]
        shift=(normals[c]*np.dot(normals[c],delta)-normals[a]*np.dot(normals[a],delta))*.105
        point=(p[a]+p[c])*.5+shift
        normal=n[a]+n[c]
        normal/=max(1e-8,np.linalg.norm(normal))
        if b[a]!=b[c]: raise ValueError('Expected rigid triangles')
        mid[key]=len(result)
        result.append((point,normal,(uv[a]+uv[c])*.5,b[a]))
        return mid[key]
    tris=[]
    for a,b1,c in faces:
        d,e,f=split(a,b1),split(b1,c),split(c,a)
        tris.extend([(a,d,f),(d,b1,e),(f,e,c),(d,e,f)])
    return result,tris

def revival(mesh, model, animation, points, normals, ids):
    """Sample Wii CHR0 at the six DS emergence beats, in 32x32 OBJ space."""
    from wii_goomba.wii_model import pose
    eye=np.array([.4,.28,1.])
    eye/=np.linalg.norm(eye)
    right=np.cross([0,1,0],eye)
    right/=np.linalg.norm(right)
    basis=np.array([right,np.cross(eye,right),eye])
    # Frame, yaw, centre x, baseline y, width and height in native texels.
    samples = [(32,-.96,15,32,19,15),(36,-.96,16,32,29,15.8),
               (42,-.96,16,32,29,15.8),(50,-.96,16,26,22,21),
               (55,-.96,17,29,20,28),(66,-.55,17,27,15.5,26)]
    for phase,(tick,yaw,x,y,w,h) in enumerate(samples):
        transform=np.array(pose(model['bones'],animation,tick))[ids]
        linear=transform[:,:3,:3]
        v=((linear@points[...,None])[...,0]+transform[:,:3,3])@camera(yaw)
        n=(np.linalg.inv(linear).transpose(0,2,1)@normals[...,None])[...,0]@camera(yaw)
        # The Wii animation uses a second shell during the handoff.
        # Keep the attached shell at full size as the limbs unfold.
        if phase<3:
            shell=ids==8
            centre=midpoint(v[shell])
            v[shell]=(v[shell]-centre)*(14/np.ptp(v[shell,0]))+centre
            if phase==0:
                v[~shell,0]*=.57
                v[~shell,1]*=.72
                n[~shell]/=[.57,.72,1.]
                v[~shell,2]-=3.2
                v[shell,2]+=2.2
            elif phase==1:
                v[ids==3,1]-=1.5
        size=np.ptp(v,axis=0)
        scale=np.array([w/size[0],h/size[1],h/size[1]])
        v*=scale
        v[:,0]+=x-midpoint(v)[0]
        v[:,1]+=32-y-v[:,1].min()
        n/=scale
        n/=np.linalg.norm(n,axis=1,keepdims=True)
        for color in ('green','red'):
            mesh['poses'].append(dict(name=f'revival-{color}-{phase}',texture=color,
                positions=v@basis,normals=n@basis))


def wii_stride(mesh, model, animation, points, normals, ids):
    """One shared framing for the whole Wii walk, including its body sway."""
    from wii_goomba.wii_model import pose
    eye=np.array([.4,.28,1.])
    eye/=np.linalg.norm(eye)
    right=np.cross([0,1,0],eye)
    right/=np.linalg.norm(right)
    basis=np.array([right,np.cross(eye,right),eye])
    samples=[]
    for frame in range(40):
        t=np.array(pose(model['bones'],animation,frame))[ids]
        linear=t[:,:3,:3]
        xyz=(linear@points[...,None])[...,0]+t[:,:3,3]
        n=(np.linalg.inv(linear).transpose(0,2,1)@normals[...,None])[...,0]
        samples.append((xyz@camera(.65),n@camera(.65)))
    all_points=np.concatenate([v for v,n in samples])
    scale=np.array([.84,.92,.92])
    centre=midpoint(all_points)[0]
    for frame,(v,n) in enumerate(samples):
        v[:,0]-=centre
        v[:,1]-=v[:,1].min()
        v*=scale
        # Keep a stable face and shell scale. Project the outermost
        # extent of the swinging limbs inside the DS clipping window.
        outer=np.maximum(abs(v[:,0])-5.,0.)/3.
        v[:,0]=np.sign(v[:,0])*(np.minimum(abs(v[:,0]),5.)+3.*np.tanh(outer))
        n[:,0]*=np.cosh(outer)**2
        v[:,0]+=8
        n/=scale
        n/=np.linalg.norm(n,axis=1,keepdims=True)
        for color in ('green','red'):
            mesh['poses'].append(dict(name=f'walk-{color}-{frame}',texture=color,
                positions=v@basis,normals=n@basis))


def convert(archive,output):
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
    from wii_goomba.wii_model import pose, polygons, decode_texture
    from PIL import Image
    model=next(m for m in archive['models'] if m['name']=='nokonokoA')
    walk=next(a for a in archive['animations'] if a['name']=='walkA')
    if [b['name'] for b in model['bones']] != ['skl_root','arm_l','arm_r','head','leg_l','foot_l','leg_r','foot_r','skl_root_shell']:
        raise ValueError("Unexpected Wii skeleton")
    vertices,triangles=polygons(model,model['meshes'][0])
    vertices,triangles=smooth(vertices,triangles)
    points,normals,uv,ids=map(np.array,zip(*vertices))
    mesh=dict(boneIds=ids,poses=[])
    for color in ['green','red']:
        for i in range(16):
            transforms=np.array(pose(model['bones'],walk,i*walk['duration']/16))[ids]
            xyz=(transforms[:,:3,:3]@points[...,None])[...,0]+transforms[:,:3,3]
            n=(np.linalg.inv(transforms[:,:3,:3]).transpose(0,2,1)@normals[...,None])[...,0]
            mesh['poses'].append(dict(name=color+'-'+str(i),texture=color,positions=xyz,normals=n))
    ds_mesh=dict(boneIds=ids,poses=mesh['poses'])
    ground(mesh)
    ground(ds_mesh,ds=True)
    mesh['poses'].extend(ds_mesh['poses'])
    if walk["duration"]==40:
        wii_stride(mesh,model,walk,points,normals,ids)
    recovery=next((a for a in archive['animations'] if a['name']=='revival'),None)
    if recovery and recovery['duration']==79:
        revival(mesh,model,recovery,points,normals,ids)
    output.mkdir(parents=True,exist_ok=True)
    sampler=model['materials'][0]['samplers'][0]
    if (sampler['mWrapU'],sampler['mWrapV'])!=('Mirror','Mirror'):
        raise ValueError('Unexpected Wii sampler')
    # Mirror the complete UV range before rendering to avoid seams at
    # triangle edges that cross a texture repeat.
    low=np.floor(uv.min(0)).astype(int)
    high=np.ceil(uv.max(0)).astype(int)
    if np.any(high-low>6): raise ValueError('Invalid Wii UV range')
    w,h=(high-low)*128
    atlas=Image.new('RGBA',(2*w,h))
    for k in range(2):
        tile=decode_texture(next(t for t in archive['textures'] if t['name']==f'nokonoko.{k+1}'))
        if tile.size!=(128,128): raise ValueError('Unexpected Wii texture dimensions')
        for x in range(low[0],high[0]):
            for y in range(low[1],high[1]):
                im=tile.transpose(Image.Transpose.FLIP_LEFT_RIGHT) if x%2 else tile
                if y%2: im=im.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
                atlas.paste(im,(k*w+(x-low[0])*128,(y-low[1])*128))
    atlas.save(output/'koopa.png')
    for frame in mesh['poses']:
        xy=uv-low
        xy[:,0]=(xy[:,0]*128+(w if frame['texture']=='red' else 0)-.5)/(2*w-1)
        xy[:,1]=1-(xy[:,1]*128-.5)/(h-1)
        rows=['# singledeck-frame -1.0212766 0 33.0212766 34.042553'
              if frame['name'].startswith('revival-') else
              '# singledeck-frame -0.5106383 0 16.5106383 34.042553']
        for tag,vs in [('v',frame['positions']),('vn',frame['normals']),('vt',xy)]:
            rows.extend(tag+' '+' '.join(f'{v:.8g}' for v in vec) for vec in vs)
        rows.extend('f '+' '.join(f'{i+1}/{i+1}/{i+1}' for i in tri) for tri in triangles)
        (output/('koopa-'+frame['name']+'.obj')).write_text('\n'.join(rows)+'\n')
    print(len(vertices),'Wii vertices,',len(triangles),'triangles,',len(mesh['poses']),'poses')


if __name__=='__main__':
    convert(json.loads(Path(sys.argv[1]).read_text()),Path(sys.argv[2])/'grounded')

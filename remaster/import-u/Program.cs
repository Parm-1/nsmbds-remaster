using System.Numerics;
using System.Text.Json;
using BfresLibrary;
using BfresLibrary.GX2;
using BfresLibrary.Helpers;
using BfresLibrary.WiiU;
using Syroot.Maths;
using Vector3 = System.Numerics.Vector3;

static Vector3 AsVector4(Vector4F value) => new(value.X, value.Y, value.Z);
static float[] Coordinates(Vector3 point) => new[] { point.X, point.Y, point.Z };

static float Sample(AnimCurve curve, float frame)
{
    if (curve.CurveType != AnimCurveType.Cubic || curve.Frames.Length == 0)
        throw new InvalidDataException("Expected a nonempty cubic animation curve");
    int key = Array.FindLastIndex(curve.Frames, value => value <= frame);
    key = Math.Max(0, key);
    float t = key + 1 == curve.Frames.Length ? 0 :
        Math.Clamp((frame - curve.Frames[key]) / (curve.Frames[key + 1] - curve.Frames[key]), 0, 1);
    var c = curve.Keys;
    var value = c[key, 0] + t * (c[key, 1] + t * (c[key, 2] + t * c[key, 3]));
    return value * (curve.Scale > 0 ? curve.Scale : 1) + (float)curve.Offset;
}

static Matrix4x4[] Pose(Model model, SkeletalAnim anim, float frame)
{
    if (anim.FlagsRotate != SkeletalAnimFlagsRotate.EulerXYZ ||
        anim.FlagsScale != SkeletalAnimFlagsScale.Maya)
        throw new InvalidDataException("Expected a Maya-scale animation with XYZ Euler rotations");
    var bones = model.Skeleton.Bones.Values.ToArray();
    var channels = anim.BoneAnims.ToDictionary(b => b.Name);
    var transforms = new Matrix4x4[bones.Length];
    var scales = new Vector3[bones.Length];

    for (int i = 0; i < bones.Length; ++i)
    {
        var bone = bones[i];
        var channel = channels[bone.Name];
        var baseData = channel.BaseData;
        if (!(channel.FlagsBase.HasFlag(BoneAnimFlagsBase.Scale) &&
              channel.FlagsBase.HasFlag(BoneAnimFlagsBase.Rotate) &&
              channel.FlagsBase.HasFlag(BoneAnimFlagsBase.Translate)))
            throw new InvalidDataException($"Expected explicit transform channels for {bone.Name}");
        var angles = baseData.Rotate;
        float[] data = new float[] { 0, baseData.Scale.X, baseData.Scale.Y, baseData.Scale.Z,
            baseData.Translate.X, baseData.Translate.Y, baseData.Translate.Z, 0,
            angles.X, angles.Y, angles.Z };
        foreach (var curve in channel.Curves)
        {
            if (curve.AnimDataOffset % 4 != 0 ||
                curve.AnimDataOffset / 4 is 0 or 7 or > 10)
                throw new InvalidDataException("Unexpected component in XYZ animation");
            data[curve.AnimDataOffset / 4] = Sample(curve, frame);
        }
        var scale = new Vector3(data[1], data[2], data[3]);
        var local = Matrix4x4.CreateScale(scale) * Matrix4x4.CreateRotationX(data[8]) *
            Matrix4x4.CreateRotationY(data[9]) * Matrix4x4.CreateRotationZ(data[10]);
        int parent = bone.ParentIndex;
        if (parent >= i || parent < -1)
            throw new InvalidDataException("Unexpected bone hierarchy order");
        if (parent >= 0 && channel.ApplySegmentScaleCompensate)
        {
            // Maya removes the parent's scale before local translation.
            var p = scales[parent];
            local *= Matrix4x4.CreateScale(1 / p.X, 1 / p.Y, 1 / p.Z);
        }
        local *= Matrix4x4.CreateTranslation(data[4], data[5], data[6]);
        scales[i] = scale;
        transforms[i] = parent >= 0 ? local * transforms[parent] : local;
    }
    return transforms;
}

if (args.Length != 2) throw new ArgumentException("Expected input directory and output JSON path");
var resources = Directory.GetFiles(args[0], "*.bfres").Order().Select(path => new ResFile(path)).ToArray();
var res = resources.Single(resource => resource.Models.ContainsKey("kuribo"));
var model = res.Models["kuribo"];
// Both feet return to the same state every 60 frames of the 180-frame clip.
var samples = Enumerable.Range(0, 16).Select(i => (name: (i / 2).ToString() + (i % 2 == 0 ? "" : "-half"), clip: "walk", frame: i * 3.75f))
    .Append((name: "compressed", clip: "damage", frame: 0f)).ToArray();
var poses = samples.Select(sample => Pose(model, res.SkeletalAnims[sample.clip], sample.frame)).ToArray();

string TextureAt(Material material, string clip, float frame)
{
    if (!res.TexPatternAnims.ContainsKey(clip))
        return material.TextureRefs[0].Name;
    var animation = res.TexPatternAnims[clip];
    var track = animation.MaterialAnimDataList.Single(t => t.Name == material.Name);
    int sampler = track.PatternAnimInfos.Select(p => p.Name).ToList().IndexOf(material.Samplers.Keys.First());
    if (sampler < 0)
        return material.TextureRefs[0].Name;
    int index = track.BaseDataList[sampler];
    int curveIndex = track.PatternAnimInfos[sampler].CurveIndex;
    if (curveIndex >= 0)
    {
        var curve = track.Curves[curveIndex];
        if (curve.CurveType != AnimCurveType.StepInt)
            throw new InvalidDataException("Expected a stepped material texture track");
        int key = Array.FindLastIndex(curve.Frames, t => t <= frame);
        if (key >= 0)
            index = (int)curve.Keys[key, 0] + (int)curve.Offset;
    }
    return animation.TextureNames.Values.ElementAt(index).Name;
}

var meshes = model.Shapes.Values.Select(shape =>
{
    var material = model.Materials.Values.ElementAt(shape.MaterialIndex);
    var wrap = material.Samplers.Values.First().TexSampler;
    var names = samples.Select(sample => TextureAt(material, sample.clip, sample.frame)).ToArray();
    var textures = names.Distinct().Select(name => {
        var texture = (Texture)res.Textures[name];
        if (texture.Width is 0 or > 256 || texture.Height is 0 or > 256 ||
            texture.Format != GX2SurfaceFormat.T_BC3_UNorm ||
            texture.CompSelR != GX2CompSel.ChannelR || texture.CompSelG != GX2CompSel.ChannelG ||
            texture.CompSelB != GX2CompSel.ChannelB || texture.CompSelA != GX2CompSel.ChannelA)
            throw new InvalidDataException($"Unexpected texture layout on {material.Name}");
        return new { texture.Name, texture.Width, texture.Height,
            wrapX = wrap.ClampX.ToString(), wrapY = wrap.ClampY.ToString(),
            bc3 = texture.GetDeswizzledData(0, 0) };
    });
    var attribs = new VertexBufferHelper(model.VertexBuffers[shape.VertexBufferIndex], res.ByteOrder);
    var position = attribs["_p0"].Data.Select(AsVector4).ToArray();
    var normal = attribs["_n0"].Data.Select(AsVector4).ToArray();
    var uv = attribs["_u0"].Data.Select(v => new[] { v.X, v.Y }).ToArray();
    var boneIds = attribs["_i0"].Data.Select(v => model.Skeleton.MatrixToBoneList[(int)v.X]).ToArray();
    if (shape.VertexSkinCount != 1 || boneIds.Any(id => model.Skeleton.Bones.Values.ElementAt(id).RigidMatrixIndex < 0))
        throw new InvalidDataException($"Expected single-bone rigid skinning on {shape.Name}");
    var lod = shape.Meshes.First();
    if (lod.PrimitiveType != GX2PrimitiveType.Triangles)
        throw new InvalidDataException("Expected an indexed triangle list");
    var indices = lod.GetIndices().Select(index => index + lod.FirstVertex).ToArray();
    if (indices.Length % 3 != 0 || indices.Any(index => index >= position.Length))
        throw new InvalidDataException($"Unexpected triangle index data on {shape.Name}");
    return new {
        name = shape.Name,
        indices,
        uv,
        textures,
        poses = poses.Select((matrices, poseId) => {
            var normalMatrices = matrices.Select(matrix => {
                if (!Matrix4x4.Invert(matrix, out var inverse))
                    throw new InvalidDataException("Singular bone transform");
                return Matrix4x4.Transpose(inverse);
            }).ToArray();
            return new { name = samples[poseId].name, texture = names[poseId],
                positions = position.Select((point, i) =>
                    Coordinates(Vector3.Transform(point, matrices[boneIds[i]]))),
                normals = normal.Select((n, i) =>
                    Coordinates(Vector3.Normalize(Vector3.TransformNormal(n, normalMatrices[boneIds[i]])))) };
        })
    };
});
using var output = File.Create(args[1]);
JsonSerializer.Serialize(output, meshes);

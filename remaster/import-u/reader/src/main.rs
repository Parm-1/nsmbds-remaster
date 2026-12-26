use serde_json::{json, Value};
fn main() {
    let p = std::env::args().nth(1).expect("input.brres");
    let a = brres::Archive::from_path(&p).unwrap();
    let mut scene = json!({"models": [],"textures": [],"animations":[],"patterns":a.pats});
    for m in a.models {
        let mut out = json!({"name":m.name,"bones":m.bones,"matrices":m.matrices,"materials":m.materials,"meshes":[]});
        for b in m.positions {
            out["positions"][&b.name] = json!(b.data);
        }
        for b in m.normals {
            out["normals"][&b.name] = json!(b.data);
        }
        for b in m.texcoords {
            out["texcoords"][&b.name] = json!(b.data);
        }
        for b in m.colors {
            out["colors"][&b.name] = json!(b.data);
        }
        for mesh in m.meshes {
            let draws:Vec<Value>=mesh.mprims.iter().map(|d|json!({"matrices":d.matrices,"count":d.num_prims,"data":d.vertex_data_buffer})).collect();
            out["meshes"].as_array_mut().unwrap().push(json!({"name":mesh.name,"pos":mesh.pos_buffer,"nrm":mesh.nrm_buffer,"uv":mesh.uv_buffer,"clr":mesh.clr_buffer,"matrix":mesh.current_matrix,"vcd":mesh.vcd,"draws":draws}));
        }
        scene["models"].as_array_mut().unwrap().push(out);
    }
    for t in a.textures {
        scene["textures"].as_array_mut().unwrap().push(json!({"name":t.name,"width":t.width,"height":t.height,"format":t.format,"data":t.data}));
    }
    for c in a.chrs {
        let nodes: Vec<Value> = c
            .nodes
            .iter()
            .map(|n| json!({"name":n.name,"flags":n.flags,"tracks":n.tracks}))
            .collect();
        let tracks: Vec<Vec<[f64; 3]>> = c
            .tracks
            .iter()
            .map(|t| {
                t.frames_data
                    .iter()
                    .map(|k| [k.frame, k.value, k.slope])
                    .collect()
            })
            .collect();
        scene["animations"]
            .as_array_mut()
            .unwrap()
            .push(json!({"name":c.name,"duration":c.frame_duration,"nodes":nodes,"tracks":tracks}));
    }
    serde_json::to_writer(std::fs::File::create(format!("{p}.json")).unwrap(), &scene).unwrap();
}

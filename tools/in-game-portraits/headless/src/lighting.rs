use serde_json::Value;

/// Shared with NativePortrait.h.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Light {
    front: f32,
    side: f32,
    height: f32,
    tilt: f32,
    turn: f32,
    roll: f32,
    intensity: f32,
    kelvin: f32,
    radius: f32,
    rgb: [f32; 3],
    shadows: u32,
}

impl Light {
    fn point(
        position: [f32; 3],
        intensity: f32,
        rgb: [f32; 3],
        radius: f32,
        shadows: bool,
    ) -> Self {
        let [front, side, height] = position;
        Self {
            front,
            side,
            height,
            tilt: 0.,
            turn: 0.,
            roll: 0.,
            intensity,
            kelvin: 0.,
            radius,
            rgb,
            shadows: shadows.into(),
        }
    }
}

pub struct Preset<'a> {
    pub name: &'a str,
    pub lights: Vec<Light>,
    pub night_grade: u32,
}

pub fn preset(settings: &Value) -> Result<Preset<'_>, Box<dyn std::error::Error>> {
    let name = settings
        .get("lighting")
        .map_or(Some("default"), Value::as_str)
        .ok_or("Lighting must be a preset name.")?;
    let point = |position, intensity, rgb| Light::point(position, intensity, rgb, 850., false);
    let white = [1.; 3];
    let lights = match name {
        "default" => {
            let data: Value = serde_json::from_str(include_str!("../data/Default.lighting.json"))?;
            let rows: [[f32; 8]; 3] = serde_json::from_value(data["lights"].clone())?;
            rows.into_iter()
                .map(
                    |[front, side, height, tilt, turn, roll, intensity, kelvin]| Light {
                        front,
                        side,
                        height,
                        tilt,
                        turn,
                        roll,
                        intensity,
                        kelvin,
                        radius: 1800.,
                        rgb: white,
                        shadows: 0,
                    },
                )
                .collect()
        }
        "vanilla" => vec![
            Light::point([185., -105., 145.], 23500., [1., 0.91, 0.82], 850., true),
            point([200., 115., 65.], 5300., [0.87, 0.91, 1.]),
        ],
        "soft" => vec![
            Light::point([175., -52., 80.], 16000., white, 600., false),
            Light::point([190., 105., 50.], 2400., white, 600., false),
        ],
        "neutral" => vec![point([150., -80., 40.], 9500., white)],
        "gold" | "gold_bright" => vec![
            point([150., -80., 40.], 24000., white),
            point([165., 35., 18.], 8700., [1., 0.86, 0.79]),
        ],
        "blue_daylight" => vec![
            point([170., -65., 105.], 16400., [0.63, 0.81, 1.]),
            point([190., 110., 50.], 4700., [0.84, 0.93, 1.]),
        ],
        "amber_softbox" => vec![
            point([165., -55., 90.], 15700., [1., 0.72, 0.45]),
            point([180., 85., 45.], 5400., [1., 0.88, 0.72]),
        ],
        "cool_rim" => vec![
            point([155., -55., 90.], 11500., [1., 0.94, 0.87]),
            point([-95., 105., 110.], 15000., [0.48, 0.69, 1.]),
        ],
        "side" => vec![Light::point(
            [65., -155., 100.],
            19000.,
            [1., 0.92, 0.84],
            850.,
            true,
        )],
        _ => return Err(format!("Unknown portrait lighting preset {name:?}.").into()),
    };
    let night_grade = match name {
        "gold" => 1,
        "gold_bright" => 2,
        _ => 0,
    };
    Ok(Preset {
        name,
        lights,
        night_grade,
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn resolves_each_documented_lighting_preset() {
        for name in [
            "default",
            "vanilla",
            "soft",
            "neutral",
            "gold",
            "gold_bright",
            "blue_daylight",
            "amber_softbox",
            "cool_rim",
            "side",
        ] {
            let settings = json!({ "lighting": name });
            let preset = preset(&settings).unwrap();
            assert_eq!(preset.name, name);
            assert!((1..=3).contains(&preset.lights.len()));
        }
        assert!(preset(&json!({ "lighting": "missing" })).is_err());
    }
}

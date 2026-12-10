use image::RgbaImage;

pub(crate) fn resample_with_coverage(
    pixels: &RgbaImage,
    w: u32,
    h: u32,
    opacity: impl Fn(u32, u32) -> f64,
) -> RgbaImage {
    let (width, height) = pixels.dimensions();
    let linear: [f64; 256] = std::array::from_fn(|value| {
        let c = value as f64 / 255.;
        if c <= 0.04045 {
            c / 12.92
        } else {
            ((c + 0.055) / 1.055).powf(2.4)
        }
    });
    let encode = |c: f64| {
        let s = if c <= 0.0031308 {
            12.92 * c
        } else {
            1.055 * c.powf(1. / 2.4) - 0.055
        };
        (255. * s.clamp(0., 1.)).round_ties_even() as u8
    };
    let step_x = f64::from(width) / f64::from(w);
    let step_y = f64::from(height) / f64::from(h);
    RgbaImage::from_fn(w, h, |x, y| {
        let left = f64::from(x) * step_x;
        let top = f64::from(y) * step_y;
        let right = (f64::from(x + 1) * step_x).min(f64::from(width));
        let bottom = (f64::from(y + 1) * step_y).min(f64::from(height));
        let mut coverage = 0.;
        let mut color = [0.; 3];
        for sy in top as u32..bottom.ceil() as u32 {
            let vertical = f64::from(sy + 1).min(bottom) - f64::from(sy).max(top);
            for sx in left as u32..right.ceil() as u32 {
                let opacity = opacity(sx, sy);
                if opacity == 0. {
                    continue;
                }
                let weight =
                    opacity * vertical * (f64::from(sx + 1).min(right) - f64::from(sx).max(left));
                coverage += weight;
                for (value, &sample) in color.iter_mut().zip(&pixels.get_pixel(sx, sy).0[..3]) {
                    *value += weight * linear[sample as usize];
                }
            }
        }
        if coverage == 0. {
            return image::Rgba([0; 4]);
        }
        let [r, g, b] = color.map(|sample| encode(sample / coverage));
        image::Rgba([
            r,
            g,
            b,
            (255. * (coverage / (step_x * step_y)).min(1.)).round_ties_even() as u8,
        ])
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn keeps_foreground_color_and_fractional_alpha() {
        let mut source = RgbaImage::from_pixel(2, 2, image::Rgba([255, 0, 0, 255]));
        source.put_pixel(0, 0, image::Rgba([0, 128, 255, 255]));
        let image =
            resample_with_coverage(&source, 1, 1, |x, y| if (x, y) == (0, 0) { 1. } else { 0. });
        assert_eq!(image.get_pixel(0, 0).0, [0, 128, 255, 64]);
    }
}

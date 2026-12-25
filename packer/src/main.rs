mod image;
mod layout;
mod web;

use std::{env, fs, process::exit};

/// Where a Pico's flash starts.
const FLASH: u32 = 0x10000000;

const USAGE: &str = "usage:
  prom-pack image --layout NAME --boot oxos_256k.bin --xbe PrometheOSXbe.xbe --out image.bin
                  [--modxo modxo.bin] [--uf2 image.uf2 [--chip rp2040|rp2350] [--radio btpad_radio.uf2]]
  prom-pack web --in wwwroot --out Assets/Web
  prom-pack layouts";

fn main() {
    let args: Vec<String> = env::args().skip(1).collect();
    let result = match args.first().map(String::as_str) {
        Some("image") => image_command(&args[1..]),
        Some("web") => web_command(&args[1..]),
        Some("layouts") => {
            for l in layout::LAYOUTS {
                println!("{:<11} {:>4}K, {:>3}K for the packed XBE", l.name, l.size / 1024, l.capacity() / 1024);
            }
            Ok(())
        }
        _ => Err(USAGE.into()),
    };
    if let Err(e) = result {
        eprintln!("{e}");
        exit(1);
    }
}

struct Options<'a>(Vec<(&'a str, &'a str)>);

impl<'a> Options<'a> {
    fn parse(args: &'a [String], known: &[&str]) -> Result<Self, String> {
        let mut found = Vec::new();
        for pair in args.chunks(2) {
            match pair {
                [name, value] if known.contains(&name.as_str()) => found.push((name.as_str(), value.as_str())),
                _ => return Err(format!("{}: unknown, or without a value\n{USAGE}", pair[0])),
            }
        }
        Ok(Options(found))
    }
    fn get(&self, name: &str) -> Option<&'a str> {
        self.0.iter().find(|o| o.0 == name).map(|o| o.1)
    }
    fn need(&self, name: &str) -> Result<&'a str, String> {
        self.get(name).ok_or(format!("{name} is missing\n{USAGE}"))
    }
}

fn read(path: &str) -> Result<Vec<u8>, String> {
    fs::read(path).map_err(|e| format!("{path}: {e}"))
}

fn write(path: &str, data: &[u8]) -> Result<(), String> {
    fs::write(path, data).map_err(|e| format!("{path}: {e}"))
}

fn image_command(args: &[String]) -> Result<(), String> {
    let o = Options::parse(args, &["--layout", "--boot", "--xbe", "--out", "--modxo", "--uf2", "--chip", "--radio"])?;
    let name = o.need("--layout")?;
    let layout = layout::find(name).ok_or(format!("{name}: no such layout (prom-pack layouts lists them)"))?;
    let family = match o.get("--chip").unwrap_or("rp2040") {
        "rp2040" => 0xE48BFF56,
        "rp2350" => 0xE48BFF59,
        c => return Err(format!("{c}: --chip is rp2040 or rp2350")),
    };
    let boot = read(o.need("--boot")?)?;
    let modxo = o.get("--modxo").map(read).transpose()?;
    let packed = image::pack(&read(o.need("--xbe")?)?)?;
    let flash = image::build(layout, &boot, &packed, modxo.as_deref())?;
    write(o.need("--out")?, &flash)?;
    if let Some(path) = o.get("--uf2") {
        let mut uf2 = image::uf2(&flash, FLASH, family);
        if let Some(radio) = o.get("--radio") {
            image::uf2_add(&mut uf2, &read(radio)?, FLASH + flash.len() as u32, family).map_err(|e| format!("{radio}: {e}"))?;
        }
        write(path, &uf2)?;
    }
    println!(
        "{}: XBE {} -> {} bytes, {} free",
        layout.name,
        packed.size,
        packed.data.len(),
        layout.capacity() - packed.data.len()
    );
    Ok(())
}

fn web_command(args: &[String]) -> Result<(), String> {
    let o = Options::parse(args, &["--in", "--out"])?;
    let (files, before, after) = web::build(o.need("--in")?, o.need("--out")?)?;
    println!("web: {files} files, {before} -> {after} bytes");
    Ok(())
}

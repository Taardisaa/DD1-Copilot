use ddsavelib::{File, Unhasher};

fn main() {
    let file = File::try_from_bin(&mut std::io::stdin().lock()).expect("invalid save");
    file.write_to_json(&mut std::io::stdout(), true, &Unhasher::empty())
        .expect("JSON conversion failed");
}

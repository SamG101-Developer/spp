use std::hint::black_box;

trait Shape {
    fn area(&self) -> u64;
}

struct Square { side: u64 }
struct Rect { w: u64, h: u64 }
struct Tri { b: u64, h: u64 }

impl Shape for Square { fn area(&self) -> u64 { self.side * self.side } }
impl Shape for Rect { fn area(&self) -> u64 { self.w * self.h } }
impl Shape for Tri { fn area(&self) -> u64 { self.b * self.h / 2 } }

fn total(shapes: &[Box<dyn Shape>]) -> u64 {
    let mut sum = 0u64;
    for s in shapes { sum += s.area(); }
    sum
}

fn main() {
    let n: u64 = black_box(1024);
    let passes: u64 = black_box(100_000);
    let seed: u64 = black_box(7);

    let mut shapes: Vec<Box<dyn Shape>> = Vec::new();
    let mut i = 0u64;
    while i < n {
        let k = (i * seed + 3) % 3;
        let x = i % 7 + 1;
        if k == 0 { shapes.push(Box::new(Square { side: x })); }
        else if k == 1 { shapes.push(Box::new(Rect { w: x, h: x + 2 })); }
        else { shapes.push(Box::new(Tri { b: x + 1, h: x * 2 })); }
        i += 1;
    }

    let mut acc = 0u64;
    let mut p = 0u64;
    while p < passes {
        acc += total(&shapes);
        p += 1;
    }
    println!("{acc}");
}

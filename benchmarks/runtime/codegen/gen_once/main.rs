use std::hint::black_box;

struct Table {
    v: Vec<u64>,
}

impl Table {
    fn at(&self, i: usize) -> &u64 {
        &self.v[i]
    }

    fn mixed(&self, i: usize, salt: u64) -> u64 {
        self.v[i].wrapping_mul(3) ^ salt
    }
}

fn main() {
    let n: usize = black_box(4096);
    let passes: u64 = black_box(50_000);
    let mut state: u64 = black_box(12345);
    let mut v: Vec<u64> = Vec::with_capacity(n);
    for _ in 0..n {
        state = state.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
        v.push(state >> 16);
    }
    let t = Table { v };

    let mut sum = 0u64;
    for pass in 0..passes {
        for j in 0..n {
            let k = (j * 7) % n;
            sum = sum.wrapping_add(*t.at(j) ^ t.mixed(k, pass));
        }
    }
    println!("{sum}");
}

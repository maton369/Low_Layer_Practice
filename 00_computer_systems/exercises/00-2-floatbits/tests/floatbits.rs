use floatbits::*;
use std::num::FpCategory;

#[test]
fn known_bit_patterns() {
    let cases: &[(f64, bool, u16, u64, Class)] = &[
        (1.0, false, 1023, 0, Class::Normal),
        (0.75, false, 1022, 1 << 51, Class::Normal),
        (0.1, false, 1019, 0x9_9999_9999_999A, Class::Normal),
        (-0.0, true, 0, 0, Class::Zero),
        (0.0, false, 0, 0, Class::Zero),
        (f64::INFINITY, false, 2047, 0, Class::Infinite),
        (f64::NEG_INFINITY, true, 2047, 0, Class::Infinite),
        (f64::from_bits(1), false, 0, 1, Class::Subnormal), // 最小の非正規化数 2^-1074
        (f64::MIN_POSITIVE, false, 1, 0, Class::Normal),    // 最小の正規化数 2^-1022
        (f64::MAX, false, 2046, (1 << 52) - 1, Class::Normal),
    ];
    for &(x, neg, e, f, class) in cases {
        let p = decompose(x);
        assert_eq!(
            p,
            Parts {
                negative: neg,
                biased_exponent: e,
                fraction: f
            },
            "decompose({x:e})"
        );
        assert_eq!(classify(&p), class, "classify({x:e})");
    }
    assert_eq!(classify(&decompose(f64::NAN)), Class::Nan);
}

/// 決定的な擬似乱数（xorshift64）。外部クレートを使わずに大量のビット列を試すため。
fn xorshift(state: &mut u64) -> u64 {
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    *state
}

#[test]
fn round_trip_and_classify_match_std_on_random_bits() {
    let mut s = 0x9E37_79B9_7F4A_7C15;
    for _ in 0..100_000 {
        let bits = xorshift(&mut s);
        let x = f64::from_bits(bits);
        let p = decompose(x);
        assert!(p.biased_exponent < 1 << 11 && p.fraction < 1 << 52);
        assert_eq!(compose(p).to_bits(), bits, "round trip {bits:#018x}");
        let want = match x.classify() {
            FpCategory::Zero => Class::Zero,
            FpCategory::Subnormal => Class::Subnormal,
            FpCategory::Normal => Class::Normal,
            FpCategory::Infinite => Class::Infinite,
            FpCategory::Nan => Class::Nan,
        };
        assert_eq!(classify(&p), want, "classify {bits:#018x}");
    }
}

#[test]
fn integer_scaled_is_exact() {
    assert_eq!(integer_scaled(0.75), Some((false, 3 << 51, -53))); // 3·2^51·2^-53 = 3/4
    assert_eq!(integer_scaled(1.0), Some((false, 1 << 52, -52)));
    assert_eq!(integer_scaled(-2.0), Some((true, 1 << 52, -51)));
    assert_eq!(integer_scaled(f64::from_bits(1)), Some((false, 1, -1074)));
    assert_eq!(
        integer_scaled(f64::MIN_POSITIVE),
        Some((false, 1 << 52, -1074))
    );
    assert_eq!(integer_scaled(0.0), Some((false, 0, -1074)));
    assert_eq!(integer_scaled(f64::INFINITY), None);
    assert_eq!(integer_scaled(f64::NAN), None);
    // 2^53 までの整数は m × 2^k で k ≥ 0 か、m を 2^-k で割り切れる形になる: 値を u64 で復元して照合する
    for n in [1u64, 3, 1000, (1 << 53) - 1, 1 << 53] {
        let (_, m, k) = integer_scaled(n as f64).unwrap();
        let back = if k >= 0 { m << k } else { m >> -k };
        assert_eq!(back, n, "integer {n}");
    }
}

#[test]
fn ulp_distance_cases() {
    let (a, b, c) = (std::hint::black_box(0.1), std::hint::black_box(0.2), 0.3);
    assert_eq!(ulp_distance(a + b, c), Some(1), "0.1+0.2 と 0.3 は隣り合う");
    assert_eq!(ulp_distance(1.0, 1.0f64.next_up()), Some(1));
    assert_eq!(ulp_distance(0.0, -0.0), Some(0));
    assert_eq!(
        ulp_distance(f64::from_bits(1), -f64::from_bits(1)),
        Some(2),
        "0 をまたぐ"
    );
    // 非正規化数の最大値と正規化数の最小値は隣り合う（間隔が途切れない: gradual underflow）
    assert_eq!(
        ulp_distance(f64::MIN_POSITIVE.next_down(), f64::MIN_POSITIVE),
        Some(1)
    );
    assert_eq!(ulp_distance(f64::MAX, f64::INFINITY), Some(1));
    assert_eq!(ulp_distance(f64::NAN, 1.0), None);
    // 2^53 の付近では 1 ULP = 2
    let p53 = 9007199254740992.0f64;
    assert_eq!(ulp_distance(p53, p53 + 2.0), Some(1));
}

#[test]
fn ulp_distance_is_symmetric_and_matches_next_up() {
    let mut s = 0x2545_F491_4F6C_DD1D;
    for _ in 0..100_000 {
        let x = f64::from_bits(xorshift(&mut s));
        if x.is_nan() || x == f64::INFINITY {
            continue;
        }
        let up = x.next_up();
        // -0.0 の next_up は最小の非正規化数で、0 との距離 1（±0 は同じ点に写す）
        assert_eq!(ulp_distance(x, up), Some(1), "{x:e}");
        assert_eq!(ulp_distance(up, x), Some(1), "{x:e}");
    }
}

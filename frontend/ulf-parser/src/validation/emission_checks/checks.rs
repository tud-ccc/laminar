//! Shared type, initializer, time, width and diagnostic checks.
use super::{Scope, ValidationError};
use crate::{ast::*, ir::type_ref_to_mlir};

pub(super) fn missing(
    id: &Identifier<'_>,
    kind: &str,
    names: impl Iterator<Item = String>,
) -> ValidationError {
    let names: Vec<_> = names.collect();
    let suggestion = names.iter().find(|candidate| {
        let a: Vec<_> = id.value.chars().collect();
        let b: Vec<_> = candidate.chars().collect();
        a.len() == b.len() && a.iter().zip(&b).filter(|(a, b)| a != b).count() == 1
    });
    let hint = suggestion
        .map(|s| format!("; did you mean `{s}`?"))
        .unwrap_or_default();
    ValidationError::at(format!("{kind} `{}` not found", id.value), id.span)
        .help(format!("available {kind}s: {}{hint}", names.join(", ")))
}

/// Scalar ports/instances have width one; explicit widths must be fixed and positive.
pub(super) fn fixed_width(width: Option<&WidthSpec<'_>>) -> Option<u64> {
    match width {
        None => Some(1),
        Some(w) => match w.terms.as_slice() {
            [WidthTerm::Integer(n)] if n.value > 0 && n.value <= i64::MAX as u64 => Some(n.value),
            _ => None,
        },
    }
}

pub(super) fn width(
    w: Option<&WidthSpec<'_>>,
    id: &Identifier<'_>,
    errors: &mut Vec<ValidationError>,
) {
    if let Some(w) = w {
        if !matches!(w.terms.as_slice(), [WidthTerm::Integer(n)] if n.value > 0 && n.value <= i64::MAX as u64)
        {
            errors.push(ValidationError::at(format!("unsupported width for `{}`", id.value), id.span)
                .help("use a single positive integer width; inferred and computed widths are not implemented"));
        }
    }
}

pub(super) fn ty(t: Option<&TypeRef<'_>>) -> String {
    match t {
        None => "i64".into(),
        Some(TypeRef::Time(_)) => "i64".into(),
        Some(TypeRef::Code(c)) => c.body.as_str().trim().into(),
        Some(TypeRef::Generic(g)) => g
            .name
            .parts
            .iter()
            .map(|p| &*p.value)
            .collect::<Vec<_>>()
            .join("."),
    }
}

/// The type as written, including type arguments, pointers and array size.
fn written(t: Option<&TypeRef<'_>>) -> String {
    let Some(TypeRef::Generic(g)) = t else {
        return ty(t);
    };
    let mut text = ty(t);
    if !g.type_args.is_empty() {
        let args: Vec<_> = g.type_args.iter().map(|a| written(Some(a))).collect();
        text += &format!("<{}>", args.join(", "));
    }
    text += &"*".repeat(g.pointers.len());
    if let Some(array) = &g.array_spec {
        match &array.size {
            Some(n) => text += &format!("[{}]", n.value),
            None => text += "[]",
        }
    }
    text
}

pub(super) fn supported_type(t: Option<&TypeRef<'_>>) -> Option<String> {
    if matches!(t, Some(TypeRef::Generic(g)) if g.array_spec.is_some() || !g.type_args.is_empty()) {
        return None;
    }
    let mapped = type_ref_to_mlir(t);
    ["i1", "i8", "i32", "i64", "f32", "f64", "none", "!llvm.ptr"]
        .contains(&mapped.as_str())
        .then_some(mapped)
}

pub(super) fn check_type(
    t: Option<&TypeRef<'_>>,
    id: &Identifier<'_>,
    errors: &mut Vec<ValidationError>,
) -> bool {
    // Validate the type text emission will actually parse. Code types bypass
    // LF alias mapping, so e.g. {=int=} must not pass just because int does.
    if supported_type(t).is_none() {
        if let Some(TypeRef::Code(code)) = t {
            errors.push(
                ValidationError::at(
                    format!("unsupported code type for `{}`: `{}`", id.value, ty(t)),
                    code.body.span,
                )
                .help("code types are passed directly to MLIR; use a supported MLIR type (i1, i8, i32, i64, f32, f64, none), or write an LF type such as int or bool without {= =}"),
            );
            return false;
        }
        errors.push(
            ValidationError::at(
                format!("unsupported type for `{}`: {}", id.value, written(t)),
                id.span,
            )
            .help("array, generic and custom types are not yet supported by frontend emission"),
        );
        return false;
    }
    true
}

pub(super) fn initializer(
    i: &Initializer<'_>,
    t: Option<&TypeRef<'_>>,
    scope: &Scope<'_>,
    errors: &mut Vec<ValidationError>,
) {
    let is_time = matches!(t, Some(TypeRef::Time(_)));
    match &i.expr {
        // Time values are i64 nanoseconds, as for timers and delays.
        Expression::Time(_) if is_time => time(&i.expr, i.span, errors),
        Expression::Time(_) => errors.push(
            ValidationError::at("a time value requires the declared type `time`", i.span)
                .help("declare the parameter or state variable as `time`"),
        ),
        Expression::Literal(LiteralExpr {
            literal: Literal::Int(n),
        }) if is_time && n.value != 0 => errors.push(
            ValidationError::at(format!("time value `{}` requires a unit", n.value), i.span)
                .help("write a duration such as 10 msec; only 0 may omit the unit"),
        ),
        Expression::ParamRef(p) if !scope.contains_key(&*p.name.value) => {
            errors.push(missing(
                &p.name,
                "value",
                scope.keys().map(|s| s.to_string()),
            ));
        }
        Expression::Code(c) if c.code.body.as_str().trim().parse::<i64>().is_err() => {
            errors.push(
                ValidationError::at("unsupported C expression initializer", i.span)
                    .help("only integer constants such as {=42=} are currently supported"),
            );
        }
        Expression::Literal(LiteralExpr {
            literal: Literal::Str(_) | Literal::Char(_),
            ..
        }) => {
            errors.push(ValidationError::at(
                "unsupported initializer in frontend emission",
                i.span,
            ));
        }
        _ => {}
    }
}

pub(super) fn typed_initializer(
    i: &Initializer<'_>,
    t: Option<&TypeRef<'_>>,
    scope: &Scope<'_>,
    errors: &mut Vec<ValidationError>,
) {
    let Some(expected) = supported_type(t) else {
        return;
    };
    if let Expression::ParamRef(p) = &i.expr {
        if let Some(actual) = scope
            .get(&*p.name.value)
            .and_then(|value| value.ty.as_ref())
        {
            if actual != &expected {
                errors.push(ValidationError::at(
                    format!("initializer reference `{}` has type `{actual}`, but expected `{expected}`", p.name.value),
                    p.name.span,
                ).help("use a value with the expected type; implicit conversions and reading port/action payloads are not implemented here"));
            }
        }
        return;
    }
    // Opaque pointers must not enter the integer/float constant emission path.
    // Other initializer forms are already rejected by initializer().
    if expected == "!llvm.ptr" {
        let constant = match &i.expr {
            Expression::Literal(LiteralExpr {
                literal: Literal::Int(_) | Literal::Bool(_) | Literal::Float(_),
            }) => true,
            Expression::Code(c) => c.code.body.as_str().trim().parse::<i64>().is_ok(),
            _ => false,
        };
        if constant {
            errors.push(
                ValidationError::at("literal initializer for pointer type is not supported", i.span)
                    .help("use an existing pointer value; integer-to-pointer conversion, including 0 as a null pointer, is not implemented"),
            );
        }
        return;
    }
    let t = ty(t);
    let integer_bits = match t.as_str() {
        "bool" | "i1" => Some(1),
        "char" | "i8" => Some(8),
        "int" | "i32" | "int32_t" | "uint32_t" | "u32" => Some(32),
        "i64" | "long" | "size_t" | "int64_t" | "uint64_t" | "u64" | "instant_t" | "interval_t" => {
            Some(64)
        }
        _ => None,
    };
    let number = match &i.expr {
        Expression::Literal(LiteralExpr {
            literal: Literal::Int(n),
        }) => Some(n.value),
        Expression::Code(c) => c.code.body.as_str().trim().parse::<i64>().ok(),
        _ => None,
    };
    let invalid = if let Some(n) = number {
        let unsigned = matches!(
            t.as_str(),
            "u32" | "uint32_t" | "u64" | "uint64_t" | "size_t"
        );
        match integer_bits {
            Some(1) => !(0..=1).contains(&n),
            Some(bits) if unsigned => n < 0 || i128::from(n) >= (1i128 << bits),
            Some(bits) if bits < 64 => n < -(1i64 << (bits - 1)) || n >= (1i64 << (bits - 1)),
            Some(_) => false,
            None => true,
        }
    } else {
        match &i.expr {
            Expression::Literal(LiteralExpr {
                literal: Literal::Bool(_),
            }) => integer_bits != Some(1),
            Expression::Literal(LiteralExpr {
                literal: Literal::Float(_),
            }) => !matches!(t.as_str(), "double" | "f64"),
            _ => false,
        }
    };
    if invalid {
        errors.push(ValidationError::at(format!("initializer cannot be emitted with declared type `{t}`"), i.span)
            .help("use a value representable by the declared type; implicit numeric conversions are not implemented"));
    }
}

pub(super) fn time(e: &Expression<'_>, span: pest::Span<'_>, errors: &mut Vec<ValidationError>) {
    let value = match e {
        Expression::Literal(LiteralExpr {
            literal: Literal::Int(i),
        }) => Some(i.value as i128),
        Expression::Time(TimeVal::Duration(d)) => {
            let factor: i128 = match &*d.unit.name.value {
                "ns" | "nsec" => 1,
                "us" | "usec" => 1000,
                "ms" | "msec" => 1_000_000,
                "s" | "sec" => 1_000_000_000,
                "min" => 60_000_000_000,
                "h" | "hour" => 3_600_000_000_000,
                "d" | "day" => 86_400_000_000_000,
                "w" | "week" => 604_800_000_000_000,
                _ => {
                    errors.push(ValidationError::at(
                        format!("unknown time unit `{}`", d.unit.name.value),
                        d.unit.name.span,
                    ));
                    return;
                }
            };
            Some(i128::from(d.value.value) * factor)
        }
        _ => None,
    };
    match value {
        Some(n) if (0..=i64::MAX as i128).contains(&n) => {}
        Some(_) => errors.push(ValidationError::at("time must fit in a non-negative i64 nanosecond value", span)),
        None => errors.push(ValidationError::at("unsupported time expression", span)
            .help("frontend time emission currently requires an integer literal or a duration such as 10 msec")),
    }
}

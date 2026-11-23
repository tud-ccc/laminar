use crate::ast::{Expression, TimeVal, TypeRef, VarRef};
use melior::ir::attribute::{BoolAttribute, FloatAttribute, IntegerAttribute, StringAttribute};
use melior::ir::r#type::IntegerType;
use melior::ir::Type;
use melior::Context;

/// Maps a LF time-unit string to its `RFlow_TimeUnitAttr` I32EnumAttr ordinal.
pub(super) fn time_unit_to_i32(unit: &str) -> i64 {
    match unit {
        "nsec" | "ns" => 0,
        "usec" | "us" => 1,
        "msec" | "ms" => 2,
        "sec" | "s" => 3,
        "min" => 4,
        "hour" | "h" => 5,
        "day" | "d" => 6,
        "week" | "w" => 7,
        other => panic!("Unknown time unit: {}", other),
    }
}

/// Converts an optional timer/period expression to `(value, unit_enum)`.
/// Returns `(0, 0)` (zero nanoseconds) when the expression is absent.
pub(super) fn expr_to_time(expr: Option<&Expression<'_>>) -> (i64, i64) {
    use crate::ast::{Expression::*, TimeVal::*};
    match expr {
        None => (0, 0),
        Some(Time(Duration(d))) => (d.value.value as i64, time_unit_to_i32(&*d.unit.name.value)),
        Some(Time(Never(_))) => (0, 0),
        Some(Time(Forever(_))) => panic!("'forever' is not a valid timer offset/period"),
        Some(Literal(le)) => {
            use crate::ast::Literal::*;
            match &le.literal {
                Int(i) => (i.value as i64, 0),
                _ => panic!("Non-integer literal is not valid for timer offset/period"),
            }
        }
        Some(other) => panic!(
            "Unsupported expression for timer offset/period: {:?}",
            other
        ),
    }
}

/// Converts a time expression to a raw nanosecond value (for `min_delay` / `min_spacing`).
pub(super) fn expr_to_ns(expr: &Expression<'_>) -> i64 {
    use crate::ast::{Expression::*, Literal::*, TimeVal::*};
    match expr {
        Time(Duration(d)) => {
            let ns_per_unit: i64 = match &*d.unit.name.value {
                "nsec" | "ns" => 1,
                "usec" | "us" => 1_000,
                "msec" | "ms" => 1_000_000,
                "sec" | "s" => 1_000_000_000,
                "min" => 60_000_000_000,
                "hour" | "h" => 3_600_000_000_000,
                "day" | "d" => 86_400_000_000_000,
                "week" | "w" => 604_800_000_000_000,
                other => panic!("Unknown time unit: {}", other),
            };
            (d.value.value as i64) * ns_per_unit
        }
        Time(Never(_)) => 0,
        Time(Forever(_)) => i64::MAX,
        Literal(le) => match &le.literal {
            Int(i) => i.value as i64,
            _ => panic!("Non-integer literal is not valid for a time expression"),
        },
        other => panic!(
            "Unsupported expression for time value: {:?} {:?}",
            other, expr
        ),
    }
}

pub(crate) fn type_ref_to_mlir(ty: Option<&TypeRef<'_>>) -> String {
    match ty {
        None => "i64".to_string(),
        Some(TypeRef::Time(_)) => "i64".to_string(),
        Some(TypeRef::Code(c)) => {
            let s = c.body.as_str().trim();
            if s.ends_with('*') {
                "!llvm.ptr".to_string()
            } else {
                s.to_string()
            }
        }
        Some(TypeRef::Generic(g)) => {
            if !g.pointers.is_empty() {
                return "!llvm.ptr".to_string();
            }
            let base: Vec<&str> = g.name.parts.iter().map(|id| &*id.value).collect();
            let base_str = base.join("::");
            if g.type_args.is_empty() {
                lf_primitive_to_mlir_type(&base_str)
            } else {
                let args: Vec<String> = g
                    .type_args
                    .iter()
                    .map(|a| type_ref_to_mlir(Some(a)))
                    .collect();
                format!(
                    "{}<{}>",
                    lf_primitive_to_mlir_type(&base_str),
                    args.join(", ")
                )
            }
        }
    }
}

pub(super) fn lf_primitive_to_mlir_type(name: &str) -> String {
    match name {
        "int" | "int32_t" | "i32" => "i32",
        "uint32_t" | "u32" => "i32",
        // reactor-uc defines instant_t and interval_t as int64_t.
        "int64_t" | "i64" | "long" | "size_t" | "instant_t" | "interval_t" => "i64",
        //TODO: size_t To be later changed to check processor type
        "uint64_t" | "u64" => "i64",
        "float" | "f32" => "f32",
        "double" | "f64" => "f64",
        "bool" | "i1" => "i1",
        "char" | "i8" => "i8",
        other => other,
    }
    .to_string()
}

fn expression_to_str(expr: &Expression<'_>) -> String {
    use crate::ast::{Expression::*, Literal::*, TimeVal::*};
    match expr {
        Time(tv) => time_val_to_str(tv),
        Literal(le) => match &le.literal {
            Int(i) => i.value.to_string(),
            Float(f) => f.value.to_string(),
            Bool(b) => b.value.to_string(),
            Str(s) => s.span.as_str().to_string(),
            Char(c) => c.span.as_str().to_string(),
        },
        Code(ce) => ce.code.body.as_str().trim().to_string(),
        ParamRef(pr) => pr.name.value.to_string(),
    }
}

pub(super) fn time_val_to_str(tv: &TimeVal<'_>) -> String {
    use crate::ast::TimeVal::*;
    match tv {
        Forever(f) => f.value.to_string(),
        Never(n) => n.value.to_string(),
        Duration(d) => format!("{} {}", d.value.value, d.unit.name.value),
    }
}

fn var_ref_to_str(vr: &VarRef<'_>) -> String {
    use crate::ast::VarRef::*;
    match vr {
        Simple(s) => {
            let alias = s
                .alias
                .as_ref()
                .map(|a| format!(" as {}", a.value))
                .unwrap_or_default();
            format!("{}{}", s.name.value, alias)
        }
        Dotted(d) => {
            let alias = d
                .alias
                .as_ref()
                .map(|a| format!(" as {}", a.value))
                .unwrap_or_default();
            format!("{}.{}{}", d.container.value, d.variable.value, alias)
        }
        Interleaved(iv) => {
            let base = iv
                .container
                .as_ref()
                .map(|c| format!("{}.{}", c.value, iv.variable.value))
                .unwrap_or_else(|| iv.variable.value.to_string());
            let alias = iv
                .alias
                .as_ref()
                .map(|a| format!(" as {}", a.value))
                .unwrap_or_default();
            format!("interleaved({}){}", base, alias)
        }
    }
}

fn trigger_ref_to_str(tr: &crate::ast::TriggerRef<'_>) -> String {
    use crate::ast::TriggerRef::*;
    match tr {
        Builtin(b) => b.trigger.span.as_str().to_string(),
        Var(v) => var_ref_to_str(v),
    }
}

fn attr_parm_val_to_str(val: &crate::ast::AttrParmValue<'_>) -> String {
    use crate::ast::AttrParmValue::*;
    match val {
        Time(tv) => time_val_to_str(tv),
        Literal(lit) => {
            use crate::ast::Literal::*;
            match lit {
                Int(i) => i.value.to_string(),
                Float(f) => f.value.to_string(),
                Bool(b) => b.value.to_string(),
                Str(s) => s.span.as_str().to_string(),
                Char(c) => c.span.as_str().to_string(),
            }
        }
    }
}

pub(super) fn instantiation_expr_to_attribute<'i>(
    ctx: &'i Context,
    expr: &crate::ast::Expression<'_>,
) -> melior::ir::Attribute<'i> {
    match expr {
        crate::ast::Expression::Literal(le) => match &le.literal {
            crate::ast::Literal::Int(i) => {
                IntegerAttribute::new(IntegerType::new(ctx, 64).into(), i.value).into()
            }
            crate::ast::Literal::Float(f) => {
                FloatAttribute::new(ctx, Type::float64(ctx), f.value).into()
            }
            crate::ast::Literal::Bool(b) => BoolAttribute::new(ctx, b.value).into(),
            crate::ast::Literal::Str(s) => StringAttribute::new(ctx, s.span.as_str()).into(),
            crate::ast::Literal::Char(c) => StringAttribute::new(ctx, c.span.as_str()).into(),
        },
        crate::ast::Expression::Code(ce) => StringAttribute::new(ctx, ce.code.body.as_str()).into(),
        crate::ast::Expression::Time(tv) => {
            StringAttribute::new(ctx, crate::ir::utility::time_val_to_str(tv).as_str()).into()
        }
        crate::ast::Expression::ParamRef(pr) => panic!(
            "instantiation parameter '{}' references another parameter; cross-reactor \
             resolution is not performed during AST emission",
            pr.name.value
        ),
    }
}

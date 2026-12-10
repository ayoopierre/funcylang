use std::io::Write;
use serde_json::json;

use crate::err::CompileError;

#[derive(Debug)]
pub struct Program {
    pub funcs: Vec<Func>,
    pub cafs: Vec<Caf>,
}

#[derive(Debug)]
pub struct Func {
    pub name: String,
    pub args: Vec<Bind>,
    pub tret: Type,
    pub body: TExpr,
}

#[derive(Debug)]
pub struct Caf {
    pub name: String,
    pub typ: Type,
    pub body: TExpr,
}

#[derive(Debug)]
pub struct Bind {
    pub lcl: u64,
    pub usage: Usage,
    pub typ: Type,
}

#[allow(unused)]
#[derive(Debug)]
pub enum Usage {
    Unused,
    Maybe,
    Once,
    Strict,
    Lazy,
}

#[derive(Debug)]
pub struct TExpr {
    pub typ: Type,
    pub expr: Expr,
}

#[derive(Clone, Debug)]
pub enum Type {
    Func(Vec<Type>, Box<Type>),
    Bool,
    Char,
    I32,
    I64,
    F32,
    F64,
    Unit,
    World,
    Pack,
    Any,
}

#[derive(Debug)]
pub enum Expr {
    Func(String),
    Caf(String),
    Blt(String),
    Loc(u64),

    App(Box<TExpr>, Vec<TExpr>),
    Let(Bind, Box<TExpr>, Box<TExpr>),
    If(Box<TExpr>, Box<TExpr>, Box<TExpr>),
    Match(Box<TExpr>, Vec<(u32, Vec<Bind>, TExpr)>),

    Pack(u32, usize),
    I32(i32),
    I64(i64),
    F32(f32),
    F64(f64),
    Char(char),
    True,
    False,
    Unit,
    World,
    Error,
}

impl Program {
    pub fn emit_json<W: Write>(&self, w: W) -> Result<(), CompileError> {
        serde_json::to_writer(w, &self.to_json())
            .map_err(|_| CompileError::Json)
    }

    pub fn emit_json_pretty<W: Write>(&self, w: W) -> Result<(), CompileError> {
        serde_json::to_writer_pretty(w, &self.to_json())
            .map_err(|_| CompileError::Json)
    }

    fn to_json(&self) -> serde_json::Value {
        let funcs: Vec<_> = self.funcs.iter().map(|f| f.to_json()).collect();
        let cafs: Vec<_> = self.cafs.iter().map(|c| c.to_json()).collect();
        json!({
            "funcs": funcs,
            "cafs": cafs,
        })
    }
}

impl Func {
    fn to_json(&self) -> serde_json::Value {
        let args: Vec<_> = self.args.iter().map(|a| a.to_json()).collect();
        json!({
            "name": self.name,
            "args": args,
            "ret": self.tret.to_json(),
            "body": self.body.to_json(),
        })
    }
}

impl Caf {
    fn to_json(&self) -> serde_json::Value {
        json!({
            "name": self.name,
            "type": self.typ.to_json(),
            "body": self.body.to_json(),
        })
    }
}

impl Bind {
    fn to_json(&self) -> serde_json::Value {
        json!({
            "loc": self.lcl,
            "usage": self.usage.to_json(),
            "type": self.typ.to_json(),
        })
    }
}

impl Usage {
    fn to_json(&self) -> serde_json::Value {
        match self {
            Usage::Unused => json!("0"),
            Usage::Maybe => json!("?"),
            Usage::Once => json!("1"),
            Usage::Strict => json!("S"),
            Usage::Lazy => json!("L"),
        }
    }
}

impl Type {
    fn to_json(&self) -> serde_json::Value {
        match self {
            Type::Func(args, ret) => {
                let args: Vec<_> = args.iter().map(|a| a.to_json()).collect();
                json!({
                    "name": "function",
                    "args": args,
                    "ret": ret.to_json(),
                })
            }
            Type::Bool => json!({"name": "i1"}),
            Type::Char => json!({"name": "i8"}),
            Type::I32 => json!({"name": "i32"}),
            Type::I64 => json!({"name": "i64"}),
            Type::F32 => json!({"name": "f32"}),
            Type::F64 => json!({"name": "f64"}),
            Type::Unit => json!({"name": "unit"}),
            Type::World => json!({"name": "world"}),
            Type::Pack => json!({"name": "pack"}),
            Type::Any => json!({"name": "any"}),
        }
    }
}

impl TExpr {
    fn to_json(&self) -> serde_json::Value {
        match &self.expr {
            Expr::Func(name) => {
                json!({
                    "expr": "func",
                    "type": self.typ.to_json(),
                    "name": name,
                })
            }
            Expr::Caf(name) => {
                json!({
                    "expr": "caf",
                    "type": self.typ.to_json(),
                    "name": name,
                })
            }
            Expr::Blt(name) => {
                json!({
                    "expr": "blt",
                    "type": self.typ.to_json(),
                    "name": name,
                })
            }
            Expr::Loc(lcl) => {
                json!({
                    "expr": "loc",
                    "type": self.typ.to_json(),
                    "loc": lcl,
                })
            }
            Expr::App(func, args) => {
                let args: Vec<_> = args.iter().map(|a| a.to_json()).collect();
                json!({
                    "expr": "app",
                    "type": self.typ.to_json(),
                    "func": func.to_json(),
                    "args": args,
                })
            }
            Expr::Let(bind, expr, body) => {
                json!({
                    "expr": "let",
                    "type": self.typ.to_json(),
                    "loc": bind.to_json(),
                    "bind": expr.to_json(),
                    "body": body.to_json(),
                })
            }
            Expr::If(cond, then, els) => {
                json!({
                    "expr": "if",
                    "type": self.typ.to_json(),
                    "cond": cond.to_json(),
                    "then": then.to_json(),
                    "else": els.to_json(),
                })
            }
            Expr::Match(scrut, alts) => {
                let alts: Vec<_> = alts.iter().map(|(tag, binds, expr)| {
                    let binds: Vec<_> = binds.iter().map(|b| b.to_json()).collect();
                    json!({
                        "tag": tag,
                        "binds": binds,
                        "body": expr.to_json(),
                    })
                }).collect();
                json!({
                    "expr": "match",
                    "type": self.typ.to_json(),
                    "scrutinee": scrut.to_json(),
                    "alts": alts,
                })
            }
            Expr::Pack(tag, arity) => {
                json!({
                    "expr": "pack",
                    "type": self.typ.to_json(),
                    "tag": tag,
                    "arity": arity,
                })
            }
            Expr::I32(val) => {
                json!({
                    "expr": "int", // TODO change back to i32
                    "val": val,
                })
            }
            Expr::I64(val) => {
                json!({
                    "expr": "i64",
                    "val": val,
                })
            }
            Expr::F32(val) => {
                json!({
                    "expr": "f32",
                    "val": val,
                })
            }
            Expr::F64(val) => {
                json!({
                    "expr": "f64",
                    "val": val,
                })
            }
            Expr::Char(val) => {
                json!({
                    "expr": "char",
                    "val": val,
                })
            }
            Expr::True => {
                json!({
                    "expr": "true",
                })
            }
            Expr::False => {
                json!({
                    "expr": "false",
                })
            }
            Expr::Unit => {
                json!({
                    "expr": "unit",
                })
            }
            Expr::World => {
                json!({
                    "expr": "world",
                })
            }
            Expr::Error => {
                json!({
                    "expr": "error",
                    "type": self.typ.to_json(),
                })
            }
        }
    }
}

impl std::fmt::Display for Program {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        for func in self.funcs.iter() {
            write!(f, "{}", func.name)?;
            for arg in func.args.iter() {
                write!(f, " {}", arg)?;
            }
            writeln!(f, " = {};", func.body)?;
        }
        for caf in self.cafs.iter() {
            writeln!(f, "{} = {};", caf.name, caf.body)?;
        }
        Ok(())
    }
}

impl std::fmt::Display for TExpr {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        match &self.expr {
            Expr::App(fun, args) => {
                write!(f, "({}", fun)?;
                for arg in args.iter() {
                    write!(f, " {}", arg)?;
                }
                write!(f, ")")?;
                Ok(())
            }
            Expr::Match(scrut, alts) => {
                write!(f, "match {} {{ ", scrut)?;
                for (tag, binds, expr) in alts.iter() {
                    write!(f, "<{}>", tag)?;
                    for bind in binds.iter() {
                        write!(f, " {}", bind)?;
                    }
                    write!(f, " -> {}, ", expr)?;
                }
                write!(f, "}}")?;
                Ok(())
            }
            Expr::Func(name) => write!(f, "{}", name),
            Expr::Caf(name) => write!(f, "{}", name),
            Expr::Blt(name) => write!(f, "#{}", name),
            Expr::Loc(lcl) => write!(f, "x{}", lcl),
            Expr::Let(bind, expr, body) => write!(f, "(let {} = {} in {})", bind, expr, body),
            Expr::If(cond, then, els) => write!(f, "(if {} then {} else {})", cond, then, els),
            Expr::Pack(tag, arity) => write!(f, "Pack{{{}, {}}}", tag, arity),
            Expr::I32(n) => write!(f, "{}", n),
            Expr::I64(n) => write!(f, "{}", n),
            Expr::F32(n) => write!(f, "{}", n),
            Expr::F64(n) => write!(f, "{}", n),
            Expr::Char(c) => {
                match *c {
                    '\n' => write!(f, "'\\n'"),
                    '\t' => write!(f, "'\\t'"),
                    '\r' => write!(f, "'\\r'"),
                    '\\' => write!(f, "'\\\\'"),
                    '\'' => write!(f, "'\\''"),
                    _ => write!(f, "'{}'", c),
                }
            }
            Expr::True => write!(f, "true"),
            Expr::False => write!(f, "false"),
            Expr::Unit => write!(f, "()"),
            Expr::World => write!(f, "#world"),
            Expr::Error => write!(f, "error"),
        }
    }
}

impl std::fmt::Display for Bind {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        write!(f, "x{}[{}]", self.lcl, self.usage)
    }
}

impl std::fmt::Display for Usage {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        match self {
            Usage::Unused => write!(f, "0"),
            Usage::Maybe => write!(f, "?"),
            Usage::Once => write!(f, "1"),
            Usage::Strict => write!(f, "S"),
            Usage::Lazy => write!(f, "L"),
        }
    }
}

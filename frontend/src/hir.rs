#![allow(unused)]

pub struct Program {
    pub funcs: Vec<Func>,
    pub cafs: Vec<Caf>,
}

pub struct Func {
    pub name: String,
    pub args: Vec<Bind>,
    pub tret: Type,
    pub body: TExpr,
}

pub struct Caf {
    pub name: String,
    pub typ: Type,
    pub body: TExpr,
}

pub struct Bind {
    pub lcl: u64,
    pub usage: Usage,
    pub typ: Type,
}

pub enum Usage {
    Unused,
    Maybe,
    Once,
    Strict,
    Lazy,
}

pub struct TExpr {
    pub typ: Type,
    pub expr: Expr,
}

#[derive(Clone)]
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

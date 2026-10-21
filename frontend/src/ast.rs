use std::collections::VecDeque;

use crate::err::{Loc, CompileError};

#[derive(Clone, Debug)]
pub struct Program {
    pub funcdecls: Vec<FuncDecl>,
    pub datadecls: Vec<DataDecl>,
    pub nwtpdecls: Vec<NwtpDecl>,
    pub typedecls: Vec<TypeDecl>,
    pub fixtdecls: Vec<(String, u32, Dir)>,
    pub aliasdecls: Vec<AliasDecl>,
}

#[derive(Clone, Debug)]
pub struct FuncDecl(pub String, pub Vec<Pat>, pub Expr);

#[derive(Clone, Debug)]
pub enum Expr {
    Var(String),
    Int(i32),
    Float(f64),
    Char(char),
    App(Box<Expr>, Box<Expr>),
    Let(Vec<(Pat, Expr)>, Box<Expr>),
    If(Box<Expr>, Box<Expr>, Box<Expr>),
    Lam(Vec<Pat>, Box<Expr>),
    Tpl(Vec<Expr>),
    Unit,
    Nil,
    True,
    False,
    World,
    Error,

    Ops(Box<Expr>, VecDeque<(String, Expr)>),
}

#[derive(Clone, Debug)]
pub enum Pat {
    Var(String),
    Cons(String, String),
    Nil,
    Unit,
    Tpl(Vec<String>),
    Ctr(String, Vec<String>),
}

#[derive(Clone, Debug)]
pub struct DataDecl(pub String, pub Vec<String>, pub Vec<Ctr>);

#[derive(Clone, Debug)]
pub struct Ctr(pub String, pub Vec<Type>);

#[derive(Clone, Debug)]
pub struct NwtpDecl(pub String, pub Vec<String>, pub String, pub Type);

#[derive(Clone, Debug)]
pub struct AliasDecl(pub String, pub Vec<String>, pub Type);

#[derive(Clone, Debug)]
pub struct TypeDecl(pub String, pub Type);

#[derive(Clone, Debug)]
pub struct Type(pub BaseType, pub Vec<Type>);

#[derive(Clone, Debug)]
pub enum BaseType {
    Var(String),
    Fun,
    Tuple(usize),
    List,
    Int,
    Float,
    Char,
    Bool,
    Unit,
    World,
    File,
    Never,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Dir {
    Left,
    Right,
}

impl Program {
    pub fn new() -> Self {
        Self {
            funcdecls: Vec::new(),
            datadecls: Vec::new(),
            nwtpdecls: Vec::new(),
            typedecls: Vec::new(),
            fixtdecls: vec![(":".into(), 5, Dir::Right)],
            aliasdecls: Vec::new(),
        }
    }

    pub fn deinfix(&mut self) -> Result<(), CompileError> {
        for func in self.funcdecls.iter_mut() {
            let FuncDecl(_, _, body) = func;
            body.deinfix(&self.fixtdecls)?;
        }
        Ok(())
    }
}

impl Expr {
    pub fn app(self, arg: Expr) -> Expr {
        Expr::App(self.into(), arg.into())
    }

    pub fn op(mut self, op: String, other: Expr) -> Expr {
        if let Expr::Ops(_, ops) = &mut self {
            ops.push_back((op, other));
            self
        } else {
            Expr::Ops(self.into(), [(op, other)].into())
        }
    }

    fn deinfix(&mut self, fixs: &Vec<(String, u32, Dir)>) -> Result<(), CompileError> {
        match self {
            Expr::App(fun, arg) => {
                fun.deinfix(fixs)?;
                arg.deinfix(fixs)?;
            }
            Expr::Let(binds, body) => {
                for (_, bind) in binds.iter_mut() {
                    bind.deinfix(fixs)?;
                }
                body.deinfix(fixs)?;
            }
            Expr::If(cond, then, els) => {
                cond.deinfix(fixs)?;
                then.deinfix(fixs)?;
                els.deinfix(fixs)?;
            }
            Expr::Lam(_, body) => {
                body.deinfix(fixs)?;
            }
            Expr::Tpl(fields) => {
                for field in fields.iter_mut() {
                    field.deinfix(fixs)?;
                }
            }
            Expr::Ops(first, rest) => {
                first.deinfix(fixs)?;
                for (_, expr) in rest.iter_mut() {
                    expr.deinfix(fixs)?;
                }
                if let Expr::Ops(first, mut rest) = std::mem::replace(self, Expr::Unit) {
                    *self = parse_prec(*first, &mut rest, 0, fixs)?;
                } else {
                    unreachable!();
                }
            }
            _ => (),
        }
        Ok(())
    }
}

fn parse_prec(mut lhs: Expr, rest: &mut VecDeque<(String, Expr)>, min_prec: u32, fixs: &Vec<(String, u32, Dir)>) -> Result<Expr, CompileError> {
    while let Some((op, _)) = rest.front() {
        let (_, prec, _) = fixs.iter().find(|(name, _, _)| name == op)
            .ok_or(CompileError::Precedence(op.clone()))?;
        if !(*prec >= min_prec) {
            break;
        }
        let (op, mut rhs) = rest.pop_front().unwrap();
        let op = Expr::Var(op);
        let op_prec = *prec;
        while let Some((op, _)) = rest.front() {
            let (_, prec, dir) = fixs.iter().find(|(name, _, _)| name == op)
                .ok_or(CompileError::Precedence(op.clone()))?;
            if !(*prec > op_prec || (*dir == Dir::Right && *prec == op_prec)) {
                break;
            }
            let new_prec = if *prec > op_prec {
                op_prec + 1
            } else {
                op_prec
            };
            rhs = parse_prec(rhs, rest, new_prec, fixs)?;
        }
        lhs = op.app(lhs).app(rhs);
    }
    Ok(lhs)
}

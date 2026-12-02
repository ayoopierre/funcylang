use std::collections::VecDeque;

use crate::err::{Loc, CompileError};

#[derive(Clone, Debug)]
pub struct Program {
    pub typeconstrs: Vec<TypeConstr>,
    pub funcdecls: Vec<FuncDecl>,
    pub typedecls: Vec<TypeDecl>,
    pub classdecls: Vec<ClassDecl>,
    pub instdecls: Vec<InstDecl>,
    pub fixtdecls: Vec<(String, u32, Dir)>,
}

#[derive(Clone, Debug)]
pub struct Ident {
    pub name: String,
    pub loc: Loc,
}

#[derive(Clone, Debug)]
pub struct FuncDecl(pub Ident, pub Vec<Pat>, pub Expr);

#[derive(Clone, Debug)]
pub enum Expr {
    Blt(String),
    Var(Ident),
    I32(i32),
    I64(i64),
    F32(f32),
    F64(f64),
    Char(char),
    App(Box<Expr>, Box<Expr>),
    Let(Pat, Box<Expr>, Box<Expr>),
    Letrec(Ident, Box<Expr>, Box<Expr>),
    If(Box<Expr>, Box<Expr>, Box<Expr>),
    Match(Box<Expr>, Vec<(Pat, Expr)>),
    Lam(Vec<Pat>, Box<Expr>),
    Tpl(Vec<Expr>),
    Unit,
    Nil,
    True,
    False,
    World,
    Error,

    Ops(Box<Expr>, VecDeque<(Ident, Expr)>),
}

#[derive(Clone, Debug)]
pub struct Pat {
    pub typ: Patt,
    pub loc: Loc,
}

#[derive(Clone, Debug)]
pub enum Patt {
    Var(Ident),
    Cons(Ident, Ident),
    Nil,
    Unit,
    Tpl(Vec<Ident>),
    Ctr(Ident, Vec<Ident>),
}

#[derive(Clone, Debug)]
pub enum TypeConstr {
    Data(DataDecl),
    Nwtp(NwtpDecl),
    Alias(AliasDecl),
}

#[derive(Clone, Debug)]
pub struct DataDecl(pub Ident, pub Vec<Ident>, pub Vec<Ctr>);

#[derive(Clone, Debug)]
pub struct Ctr(pub Ident, pub Vec<Type>);

#[derive(Clone, Debug)]
pub struct NwtpDecl(pub Ident, pub Vec<Ident>, pub Ident, pub Type);

#[derive(Clone, Debug)]
pub struct AliasDecl(pub Ident, pub Vec<Ident>, pub Type);

#[derive(Clone, Debug)]
pub struct TypeDecl(pub Ident, pub PolyType);

#[derive(Clone, Debug)]
pub struct MethodDecl(pub Ident, pub Type);

#[derive(Clone, Debug)]
pub struct ClassDecl(pub Vec<ClassQuant>, pub Ident, pub Ident, pub Vec<MethodDecl>);

#[derive(Clone, Debug)]
pub struct InstDecl(pub Vec<ClassQuant>, pub Ident, pub Type, pub Vec<FuncDecl>);

#[derive(Clone, Debug)]
pub struct PolyType(pub Vec<ClassQuant>, pub Type);

#[derive(Clone, Debug)]
pub struct ClassQuant(pub Ident, pub Ident);

#[derive(Clone, Debug)]
pub struct Type(pub BaseType, pub Vec<Type>, pub Loc);

#[derive(Clone, Debug)]
pub enum BaseType {
    Var(Ident),
    Fun,
    Tuple(usize),
    List,
    I32,
    I64,
    F32,
    F64,
    Char,
    Bool,
    Unit,
    World,
    File,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Dir {
    Left,
    Right,
}

impl Program {
    pub fn new() -> Self {
        Self {
            typeconstrs: Vec::new(),
            funcdecls: Vec::new(),
            typedecls: Vec::new(),
            classdecls: Vec::new(),
            instdecls: Vec::new(),
            fixtdecls: vec![(":".into(), 5, Dir::Right)],
        }
    }

    pub fn deinfix(&mut self) -> Result<(), CompileError> {
        for func in self.funcdecls.iter_mut() {
            let FuncDecl(_, _, body) = func;
            body.deinfix(&self.fixtdecls)?;
        }
        for inst in self.instdecls.iter_mut() {
            let InstDecl(_, _, _, methods) = inst;
            for method in methods.iter_mut() {
                let FuncDecl(_, _, body) = method;
                body.deinfix(&self.fixtdecls)?;
            }
        }
        Ok(())
    }
}

impl Expr {
    pub fn app(self, arg: Expr) -> Expr {
        Expr::App(self.into(), arg.into())
    }

    pub fn op(mut self, op: Ident, other: Expr) -> Expr {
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
            Expr::Let(_, bind, body) => {
                bind.deinfix(fixs)?;
                body.deinfix(fixs)?;
            }
            Expr::Letrec(_, bind, body) => {
                bind.deinfix(fixs)?;
                body.deinfix(fixs)?;
            }
            Expr::If(cond, then, els) => {
                cond.deinfix(fixs)?;
                then.deinfix(fixs)?;
                els.deinfix(fixs)?;
            }
            Expr::Match(scrut, alts) => {
                scrut.deinfix(fixs)?;
                for (_, alt) in alts.iter_mut() {
                    alt.deinfix(fixs)?;
                }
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

impl Pat {
    pub fn new(typ: Patt, loc: Loc) -> Pat {
        Pat { typ, loc }
    }
}

fn parse_prec(mut lhs: Expr, rest: &mut VecDeque<(Ident, Expr)>, min_prec: u32, fixs: &Vec<(String, u32, Dir)>) -> Result<Expr, CompileError> {
    while let Some((op, _)) = rest.front() {
        let (_, prec, _) = fixs.iter().find(|(name, _, _)| name == &op.name)
            .ok_or(CompileError::Precedence(op.loc, op.name.clone()))?;
        if !(*prec >= min_prec) {
            break;
        }
        let (op, mut rhs) = rest.pop_front().unwrap();
        let op = Expr::Var(op);
        let op_prec = *prec;
        while let Some((op, _)) = rest.front() {
            let (_, prec, dir) = fixs.iter().find(|(name, _, _)| name == &op.name)
                .ok_or(CompileError::Precedence(op.loc, op.name.clone()))?;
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

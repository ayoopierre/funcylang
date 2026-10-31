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
pub struct Expr {
    pub loc: Loc,
    pub typ: Exprt,
}

#[derive(Clone, Debug)]
pub enum Exprt {
    Var(Ident),
    Int(i32),
    Float(f64),
    Char(char),
    App(Box<Expr>, Box<Expr>),
    Let(Vec<(Pat, Expr)>, Box<Expr>),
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
    typ: Patt,
    loc: Loc,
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
        Ok(())
    }
}

impl Expr {
    pub fn new(typ: Exprt, loc: Loc) -> Expr {
        Expr { typ, loc }
    }

    pub fn app(self, arg: Expr) -> Expr {
        let sum = self.loc + arg.loc;
        Expr::new(Exprt::App(self.into(), arg.into()), sum)
    }

    pub fn op(mut self, op: Ident, other: Expr) -> Expr {
        if let Exprt::Ops(_, ops) = &mut self.typ {
            ops.push_back((op, other));
            self
        } else {
            let sum = self.loc + other.loc;
            Expr::new(Exprt::Ops(self.into(), [(op, other)].into()), sum)
        }
    }

    fn deinfix(&mut self, fixs: &Vec<(String, u32, Dir)>) -> Result<(), CompileError> {
        match &mut self.typ {
            Exprt::App(fun, arg) => {
                fun.deinfix(fixs)?;
                arg.deinfix(fixs)?;
            }
            Exprt::Let(binds, body) => {
                for (_, bind) in binds.iter_mut() {
                    bind.deinfix(fixs)?;
                }
                body.deinfix(fixs)?;
            }
            Exprt::If(cond, then, els) => {
                cond.deinfix(fixs)?;
                then.deinfix(fixs)?;
                els.deinfix(fixs)?;
            }
            Exprt::Match(scrut, alts) => {
                scrut.deinfix(fixs)?;
                for (_, alt) in alts.iter_mut() {
                    alt.deinfix(fixs)?;
                }
            }
            Exprt::Lam(_, body) => {
                body.deinfix(fixs)?;
            }
            Exprt::Tpl(fields) => {
                for field in fields.iter_mut() {
                    field.deinfix(fixs)?;
                }
            }
            Exprt::Ops(first, rest) => {
                first.deinfix(fixs)?;
                for (_, expr) in rest.iter_mut() {
                    expr.deinfix(fixs)?;
                }
                if let Exprt::Ops(first, mut rest) = std::mem::replace(&mut self.typ, Exprt::Unit) {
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
        let loc = op.loc;
        let op = Expr::new(Exprt::Var(op), loc);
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

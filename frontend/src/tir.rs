#![allow(unused)]

use std::collections::{HashMap, HashSet, VecDeque};

use crate::ast;
use crate::err::CompileError;

struct Func {
    args: Vec<Pat>,
    body: Expr,
    typ: Option<PolyType>,
}

struct TypeDecl {
    kind: Kind,
    nwtp: bool,
}

struct TypeAlias {
    kind: Kind,
    args: Vec<TypeVar>,
    body: Type,
}

#[derive(Clone, PartialEq, Eq, Debug)]
enum Kind {
    Var(KindVar),
    Star,
    Arrow(Box<Kind>, Box<Kind>),
}

struct PolyType {
    quants: Vec<ClassQuant>,
    typ: Type,
}

struct ClassQuant {
    cls: String,
    typ: TypeVar,
}

struct Class {
    kind: Kind,
}

struct Type {
    base: BaseType,
    args: Vec<Type>,
}

enum BaseType {
    Var(TypeVar),
    Decl(String),
    Func,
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

struct Expr {

}

struct Pat {

}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
struct KindVar(u64);

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
struct TypeVar(u64);

struct Context {
    aliases: HashMap<String, TypeAlias>,
    types: HashMap<String, TypeDecl>,
    classes: HashMap<String, Class>,

    varmap: HashMap<String, (TypeVar, Kind)>,
    currtype: u64,
    currkind: u64,
}

pub fn typecheck(prog: &ast::Program) -> Result<(), CompileError> {
    let mut ctx = Context {
        aliases: HashMap::new(),
        types: HashMap::new(),
        classes: HashMap::new(),
        varmap: HashMap::new(),
        currtype: 0,
        currkind: 0,
    };

    ctx.load_typeconstrs(prog)?;
    ctx.load_classes(prog)?;

    Ok(())
}

impl Context {
    fn load_typeconstrs(&mut self, prog: &ast::Program) -> Result<(), CompileError> {
        let mut typenames = HashSet::new();
        for constr in prog.typeconstrs.iter() {
            match constr {
                ast::TypeConstr::Data(ast::DataDecl(ident, ..)) |
                ast::TypeConstr::Nwtp(ast::NwtpDecl(ident, ..)) |
                ast::TypeConstr::Alias(ast::AliasDecl(ident, ..)) => {
                    if !typenames.insert(&ident.name) {
                        return Err(CompileError::TypeExists(ident.loc, ident.name.clone()));
                    }
                }
            }
        }
        for constr in prog.typeconstrs.iter() {
            match constr {
                ast::TypeConstr::Data(data) => {
                    let ast::DataDecl(ident, args, ctrs) = data;

                    let mut kargs = Vec::new();
                    for arg in args.iter() {
                        let (_, karg) = self.varmap_add(arg)?;
                        kargs.push(karg);
                    }

                    let mut constraints = VecDeque::new();
                    for ast::Ctr(_, fields) in ctrs.iter() {
                        for field in fields.iter() {
                            let kfield = self.infer_kind(&mut constraints, field, true)?;
                            constraints.push_back((kfield, Kind::Star));
                        }
                    }

                    let mut ktype = Kind::Star;
                    for karg in kargs.into_iter().rev() {
                        ktype = Kind::Arrow(karg.into(), ktype.into());
                    }

                    KindSolver::new(constraints, &mut ktype).digest()
                        .map_err(|e| CompileError::Context(ident.loc, "data definition", e.into()))?;
                    println!("{} :: {}", ident.name, ktype);
                    self.types.insert(ident.name.clone(), TypeDecl { kind: ktype, nwtp: false });
                }
                ast::TypeConstr::Nwtp(nwtp) => {
                    let ast::NwtpDecl(ident, args, _, field) = nwtp;

                    let mut kargs = Vec::new();
                    for arg in args.iter() {
                        let (_, karg) = self.varmap_add(arg)?;
                        kargs.push(karg);
                    }

                    let mut constraints = VecDeque::new();
                    let kfield = self.infer_kind(&mut constraints, field, true)?;
                    constraints.push_back((kfield, Kind::Star));

                    let mut ktype = Kind::Star;
                    for karg in kargs.into_iter().rev() {
                        ktype = Kind::Arrow(karg.into(), ktype.into());
                    }

                    KindSolver::new(constraints, &mut ktype).digest()
                        .map_err(|e| CompileError::Context(ident.loc, "newtype definition", e.into()))?;
                    println!("{} :: {}", ident.name, ktype);
                    self.types.insert(ident.name.clone(), TypeDecl { kind: ktype, nwtp: true });
                }
                ast::TypeConstr::Alias(alias) => {
                    let ast::AliasDecl(ident, args, body) = alias;

                    let mut kargs = Vec::new();
                    let mut varargs = Vec::new();
                    for arg in args.iter() {
                        let (var, karg) = self.varmap_add(arg)?;
                        varargs.push(var);
                        kargs.push(karg);
                    }

                    let mut constraints = VecDeque::new();
                    let kbody = self.infer_kind(&mut constraints, body, true)?;

                    let mut ktype = kbody;
                    for karg in kargs.into_iter().rev() {
                        ktype = Kind::Arrow(karg.into(), ktype.into());
                    }

                    KindSolver::new(constraints, &mut ktype).digest()
                        .map_err(|e| CompileError::Context(ident.loc, "type alias definition", e.into()))?;
                    println!("{} :: {}", ident.name, ktype);

                    // TODO load actual body
                    self.aliases.insert(ident.name.clone(), TypeAlias { kind: ktype, args: varargs, body: Type { base: BaseType::Never, args: vec![] } });
                    todo!();
                }
            }
            self.varmap.clear();
        }
        Ok(())
    }

    fn load_classes(&mut self, prog: &ast::Program) -> Result<(), CompileError> {
        for class in prog.classdecls.iter() {
            let ast::ClassDecl(quants, ident, var, methods) = class;
            let mut constraints = VecDeque::new();

            for ast::ClassQuant(cls, var) in quants.iter() {
                let cls = self.classes.get(&cls.name)
                    .ok_or(CompileError::ClassNotFound(cls.loc, cls.name.clone()))?;
                let kcls = cls.kind.clone();
                let (_, kvar) = self.varmap_put(&var);
                constraints.push_back((kcls, kvar));
            }

            let (_, mut kcls) = self.varmap_add(&var)?;
            for ast::MethodDecl(_, tmethod) in methods.iter() {
                let kmethod = self.infer_kind(&mut constraints, tmethod, false)?;
                constraints.push_back((kmethod, Kind::Star));
                // TODO clear typevars from function type
            }

            KindSolver::new(constraints, &mut kcls).digest()
                .map_err(|e| CompileError::Context(ident.loc, "class definition", e.into()))?;
            println!("{} {} :: {}", ident.name, var.name, kcls);
            if self.classes.insert(ident.name.clone(), Class { kind: kcls }).is_some() {
                return Err(CompileError::ClassExists(ident.loc, ident.name.clone()));
            }

            self.varmap.clear();
        }
        Ok(())
    }

    fn infer_kind(&mut self, constraints: &mut VecDeque<(Kind, Kind)>, typ: &ast::Type, strict: bool) -> Result<Kind, CompileError> {
        let ast::Type(base, args, _) = typ;
        let kleft = self.kindof(base, strict)?;
        let kres = Kind::Var(self.next_kindvar());
        let mut kapp = kres.clone();
        for arg in args.iter().rev() {
            let karg = self.infer_kind(constraints, arg, strict)?;
            kapp = Kind::Arrow(karg.into(), kapp.into());
        }
        constraints.push_back((kleft, kapp));
        Ok(kres)
    }

    fn kindof(&mut self, base: &ast::BaseType, strict: bool) -> Result<Kind, CompileError> {
        match base {
            ast::BaseType::Var(ident) => {
                if let Some(decl) = self.types.get(&ident.name) {
                    Ok(decl.kind.clone())
                } else if let Some(alias) = self.aliases.get(&ident.name) {
                    Ok(alias.kind.clone())
                } else  {
                    if strict {
                        let (_, kind) = self.varmap_get(&ident)?;
                        Ok(kind)
                    } else {
                        let (_, kind) = self.varmap_put(&ident);
                        Ok(kind)
                    }
                }
            }
            ast::BaseType::Fun => {
                Ok(Kind::Arrow(Kind::Star.into(), Kind::Arrow(Kind::Star.into(), Kind::Star.into()).into()))
            }
            ast::BaseType::Tuple(n) => {
                let mut kind = Kind::Star;
                for _ in 0..(*n) {
                    kind = Kind::Arrow(Kind::Star.into(), kind.into());
                }
                Ok(kind)
            }
            ast::BaseType::List => {
                Ok(Kind::Arrow(Kind::Star.into(), Kind::Star.into()))
            }
            ast::BaseType::Int => {
                Ok(Kind::Star)
            }
            ast::BaseType::Float => {
                Ok(Kind::Star)
            }
            ast::BaseType::Char => {
                Ok(Kind::Star)
            }
            ast::BaseType::Bool => {
                Ok(Kind::Star)
            }
            ast::BaseType::Unit => {
                Ok(Kind::Star)
            }
            ast::BaseType::World => {
                Ok(Kind::Star)
            }
            ast::BaseType::File => {
                Ok(Kind::Star)
            }
            ast::BaseType::Never => {
                Ok(Kind::Star)
            }
        }
    }

    fn varmap_add(&mut self, ident: &ast::Ident) -> Result<(TypeVar, Kind), CompileError> {
        let var = self.next_typevar();
        let kind = Kind::Var(self.next_kindvar());
        if self.varmap.insert(ident.name.clone(), (var, kind.clone())).is_some() {
            Err(CompileError::VarExists(ident.loc, ident.name.clone()))
        } else {
            Ok((var, kind))
        }
    }

    fn varmap_put(&mut self, ident: &ast::Ident) -> (TypeVar, Kind) {
        if let Some((var, kind)) = self.varmap.get(&ident.name) {
            (*var, kind.clone())
        } else {
            let var = self.next_typevar();
            let kind = Kind::Var(self.next_kindvar());
            self.varmap.insert(ident.name.clone(), (var, kind.clone()));
            (var, kind)
        }
    }

    fn varmap_get(&self, ident: &ast::Ident) -> Result<(TypeVar, Kind), CompileError> {
        if let Some((var, kind)) = self.varmap.get(&ident.name) {
            Ok((*var, kind.clone()))
        } else {
            Err(CompileError::VarNotFound(ident.loc, ident.name.clone()))
        }
    }

    fn next_typevar(&mut self) -> TypeVar {
        self.currtype += 1;
        TypeVar(self.currtype)
    }

    fn next_kindvar(&mut self) -> KindVar {
        self.currkind += 1;
        KindVar(self.currkind)
    }
}

struct KindSolver<'k> {
    constraints: VecDeque<(Kind, Kind)>,
    target: &'k mut Kind,
}

impl<'k> KindSolver<'k> {
    fn new(constraints: VecDeque<(Kind, Kind)>, target: &'k mut Kind) -> Self {
        Self {
            constraints,
            target,
        }
    }

    fn digest(mut self) -> Result<(), CompileError> {
        while let Some((k1, k2)) = self.constraints.pop_front() {
            self.constr(k1, k2)?;
        }
        Ok(())
    }

    fn constr(&mut self, k1: Kind, k2: Kind) -> Result<(), CompileError> {
        if k1 == k2 {
            return Ok(());
        }
        match (k1, k2) {
            (Kind::Var(var), kind) => self.bind(var, kind),
            (kind, Kind::Var(var)) => self.bind(var, kind),
            (Kind::Arrow(left1, right1), Kind::Arrow(left2, right2)) => {
                self.constraints.push_front((*left1, *left2));
                self.constraints.push_front((*right1, *right2));
                Ok(())
            }
            (Kind::Star, Kind::Star) => Ok(()),
            (k1, k2) => {
                Err(CompileError::Kind(format!("kinds don't match ({} & {})", k1, k2)))
            }
        }
    }

    fn bind(&mut self, var: KindVar, kind: Kind) -> Result<(), CompileError> {
        if let Kind::Var(other) = &kind && var == *other {
            return Ok(());
        }
        if kind.occurs(var) {
            return Err(CompileError::Kind(format!("recursive kind ({} = {})", Kind::Var(var), kind)));
        }
        for (k1, k2) in self.constraints.iter_mut() {
            k1.subst(var, &kind);
            k2.subst(var, &kind);
        }
        self.target.subst(var, &kind);
        Ok(())
    }
}

impl Kind {
    fn subst(&mut self, var: KindVar, new: &Kind) {
        match self {
            Kind::Var(k) => {
                if *k == var {
                    *self = new.clone();
                }
            }
            Kind::Arrow(left, right) => {
                left.subst(var, new);
                right.subst(var, new);
            }
            Kind::Star => (),
        }
    }

    fn free(&self, free: &mut Vec<KindVar>) {
        match self {
            Kind::Var(k) => {
                if !free.contains(k) {
                    free.push(*k);
                }
            }
            Kind::Arrow(left, right) => {
                left.free(free);
                right.free(free);
            }
            Kind::Star => (),
        }
    }

    fn occurs(&self, var: KindVar) -> bool {
        let mut free = Vec::new();
        self.free(&mut free);
        free.contains(&var)
    }

    fn genr(&mut self, ctx: &mut Context) {
        let mut free = Vec::new();
        self.free(&mut free);
        for var in free.into_iter() {
            let new = Kind::Var(ctx.next_kindvar());
            self.subst(var, &new);
        }
    }
}

impl std::fmt::Display for Kind {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        match self {
            Kind::Star => {
                write!(f, "*")
            }
            Kind::Var(KindVar(k)) => {
                write!(f, "k{}", k)
            }
            Kind::Arrow(left, right) => {
                if let Kind::Arrow(..) = **left {
                    write!(f, "({}) -> {}", left, right)
                } else {
                    write!(f, "{} -> {}", left, right)
                }
            }
        }
    }
}

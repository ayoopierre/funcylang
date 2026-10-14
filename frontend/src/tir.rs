#![allow(unused)]

use std::collections::{HashMap, HashSet, VecDeque};
use std::iter::zip;

use crate::ast;

#[derive(Debug)]
struct Context {
    currtype: u64,
    currloc: u64,
    typemap: HashMap<String, TypeVar>,
    ctrsmap: HashMap<String, (Vec<Type>, Type)>,
    locstack: Vec<(String, LocVar)>,
    typedecls: HashMap<String, TypeDecl>,
    funcnames: HashSet<String>,
    functypes: HashMap<String, Type>,
    funcdecls: Vec<(String, Func)>,
}

#[derive(Clone, Debug)]
struct Func(Vec<Pat>, Expr);

#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
struct LocVar(u64);

#[derive(Clone, Debug)]
enum Expr {
    Fun(String),
    Loc(LocVar),

    App(Box<Expr>, Box<Expr>),
    Let(Vec<(Pat, Expr)>, Box<Expr>),
    If(Box<Expr>, Box<Expr>, Box<Expr>),
    Lam(Vec<Pat>, Box<Expr>),
    Tpl(Vec<Expr>),

    Int(i32),
    Float(f64),
    Char(char),
    Unit,
    Nil,
    True,
    False,
    World,
    Error,
}

#[derive(Clone, Debug)]
enum Pat {
    Loc(Option<LocVar>),
    Cons(Option<LocVar>, Option<LocVar>),
    Nil,
    Unit,
    Tpl(Vec<Option<LocVar>>),
    Ctr(String, Vec<Option<LocVar>>),
}

#[derive(Clone, Debug)]
enum TypeDecl {
    Data(usize),
    Nwtp(usize),
    Alias(Vec<TypeVar>, Type),
}

#[derive(Clone, Debug, PartialEq, Eq)]
struct Type {
    base: BaseType,
    params: Vec<Type>,
}

#[derive(Clone, Debug, PartialEq, Eq)]
enum BaseType {
    Var(TypeVar),
    Decl(String),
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
    Never(TypeVar),
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
struct TypeVar(u64);

impl TypeDecl {
    fn arity(&self) -> usize {
        match self {
            TypeDecl::Data(n) => *n,
            TypeDecl::Nwtp(n) => *n,
            TypeDecl::Alias(params, _) => params.len(),
        }
    }
}

impl Context {
    fn new(prog: &ast::Program) -> Context {
        let mut typedecls = HashMap::new();

        for ast::DataDecl(name, params, _) in prog.datadecls.iter() {
            let typedecl = TypeDecl::Data(params.len());
            if typedecls.insert(name.clone(), typedecl).is_some() {
                panic!("type with this name already exists: {}", name);
            }
        }

        for ast::NwtpDecl(name, params, ..) in prog.nwtpdecls.iter() {
            let typedecl = TypeDecl::Nwtp(params.len());
            if typedecls.insert(name.clone(), typedecl).is_some() {
                panic!("type with this name already exists: {}", name);
            }
        }

        Context {
            currtype: 0,
            currloc: 0,
            typemap: HashMap::new(),
            ctrsmap: HashMap::new(),
            locstack: Vec::new(),
            funcnames: HashSet::new(),
            functypes: HashMap::new(),
            funcdecls: Vec::new(),
            typedecls
        }
    }

    fn load_aliases(&mut self, aliases: &Vec<ast::AliasDecl>) {
        for ast::AliasDecl(name, params, typ) in aliases.iter() {
            self.reset();
            let mut varparams = Vec::new();
            for param in params.iter() {
                if self.name_used(param) {
                    panic!("type name already used: {}", param);
                }
                let var = self.next_typevar();
                self.typemap.insert(param.to_string(), var);
                varparams.push(var);
            }

            let scheme = self.load_type(typ, false);
            let typedecl = TypeDecl::Alias(varparams, scheme);
            if self.typedecls.insert(name.clone(), typedecl).is_some() {
                panic!("type with this name already exists: {}", name);
            }
        }
    }

    fn add_ctrs(&mut self, prog: &ast::Program) {
        let constyp = Type {
            base: BaseType::Fun,
            params: vec![
                Type {
                    base: BaseType::Var(TypeVar(1)),
                    params: vec![],
                },
                Type {
                    base: BaseType::Fun,
                    params: vec![
                        Type {
                            base: BaseType::List,
                            params: vec![
                                Type {
                                    base: BaseType::Var(TypeVar(1)),
                                    params: vec![],
                                },
                            ],
                        },
                        Type {
                            base: BaseType::List,
                            params: vec![
                                Type {
                                    base: BaseType::Var(TypeVar(1)),
                                    params: vec![],
                                },
                            ],
                        },
                    ],
                },
            ],
        };
        self.functypes.insert(":".into(), constyp);
        self.funcnames.insert(":".into());

        for ast::DataDecl(name, params, ctrs) in prog.datadecls.iter() {
            self.reset();
            let mut outtype = Type {
                base: BaseType::Decl(name.clone()),
                params: Vec::new(),
            };
            for param in params.iter() {
                if self.name_used(param) {
                    panic!("type name already used: {}", param);
                }
                let base = self.get_typevar(param);
                outtype.params.push(Type { base, params: vec![] });
            }
            for ast::Ctr(ctrname, ctrparams) in ctrs.iter() {
                let mut typ = outtype.clone();
                let mut maptypes = Vec::new();
                for param in ctrparams.iter().rev() {
                    let intype = self.load_type(param, true);
                    maptypes.push(intype.clone());
                    typ = Type {
                        base: BaseType::Fun,
                        params: vec![intype, typ],
                    };
                }
                self.functypes.insert(ctrname.clone(), typ);
                self.funcnames.insert(ctrname.clone());
                if self.ctrsmap.insert(ctrname.clone(), (maptypes, outtype.clone())).is_some() {
                    panic!("constructor name already used: {}", ctrname);
                }
            }
        }

        for ast::NwtpDecl(name, params, ctrname, intype) in prog.nwtpdecls.iter() {
            self.reset();
            let mut outtype = Type {
                base: BaseType::Decl(name.clone()),
                params: Vec::new(),
            };
            for param in params.iter() {
                if self.name_used(param) {
                    panic!("type name already used: {}", param);
                }
                let base = self.get_typevar(param);
                outtype.params.push(Type { base, params: vec![] });
            }
            let intype = self.load_type(intype, true);
            let typ = Type {
                base: BaseType::Fun,
                params: vec![intype.clone(), outtype.clone()],
            };
            self.functypes.insert(ctrname.clone(), typ);
            self.funcnames.insert(ctrname.clone());
            if self.ctrsmap.insert(ctrname.clone(), (vec![intype], outtype)).is_some() {
                panic!("constructor name already used: {}", ctrname);
            }
        }
    }

    fn load_typedecls(&mut self, decls: &Vec<ast::TypeDecl>) {
        for ast::TypeDecl(name, typ) in decls.iter() {
            self.reset();
            let typ = self.load_type(typ, true);
            if self.functypes.insert(name.clone(), typ).is_some() {
                panic!("type for this global already declared: {}", name);
            }
        }
    }

    fn name_used(&self, name: &str) -> bool {
        self.typemap.contains_key(name) || self.typedecls.contains_key(name)
    }

    fn get_typevar(&mut self, name: &str) -> BaseType {
        if let Some(var) = self.typemap.get(name) {
            BaseType::Var(*var)
        } else {
            let var = self.next_typevar();
            self.typemap.insert(name.to_string(), var);
            BaseType::Var(var)
        }
    }

    fn next_typevar(&mut self) -> TypeVar {
        self.currtype += 1;
        TypeVar(self.currtype)
    }

    fn get_locvar(&self, name: &str) -> Option<LocVar> {
        self.locstack.iter().rev().find(|(loc, _)| loc == name).map(|(_, var)| *var)
    }

    fn push_locvar(&mut self, name: &str) -> LocVar {
        let var = self.next_locvar();
        self.locstack.push((name.to_string(), var));
        var
    }

    fn pop_locvar(&mut self) {
        self.locstack.pop();
    }

    fn next_locvar(&mut self) -> LocVar {
        self.currloc += 1;
        LocVar(self.currloc)
    }

    fn reset(&mut self) {
        self.currtype = 0;
        self.typemap.clear();
    }

    fn load_type(&mut self, typ: &ast::Type, strict: bool) -> Type {
        let mut base = match &typ.0 {
            ast::BaseType::Var(name) => {
                if self.typedecls.contains_key(name) {
                    BaseType::Decl(name.clone())
                } else {
                    self.get_typevar(name)
                }
            }
            ast::BaseType::Fun => BaseType::Fun,
            ast::BaseType::Tuple(n) => BaseType::Tuple(*n),
            ast::BaseType::List => BaseType::List,
            ast::BaseType::Int => BaseType::Int,
            ast::BaseType::Float => BaseType::Float,
            ast::BaseType::Char => BaseType::Char,
            ast::BaseType::Bool => BaseType::Bool,
            ast::BaseType::Unit => BaseType::Unit,
            ast::BaseType::World => BaseType::World,
            ast::BaseType::File => BaseType::File,
            ast::BaseType::Never => BaseType::Never(self.next_typevar()),
        };

        let mut params = Vec::new();
        for param in typ.1.iter() {
            params.push(self.load_type(param, true));
        }

        if strict {
            if params.len() < self.arity(&base) {
                panic!("too few type arguments");
            }

            while let BaseType::Decl(name) = &base {
                if let Some(TypeDecl::Alias(vars, scheme)) = self.typedecls.get(name) {
                    let mut rest = params.split_off(self.arity(&base));
                    let mut aliased = scheme.clone();
                    let mut tmap = HashMap::new();
                    for (var, typ) in zip(vars.iter(), params.into_iter()) {
                        tmap.insert(*var, typ);
                    }
                    aliased.inst(&tmap); // maybe TODO
                    Type { base, params } = aliased;
                    params.append(&mut rest);

                    if params.len() < self.arity(&base) {
                        panic!("too few type arguments");
                    }
                } else {
                    break;
                }
            }

            if params.len() > self.arity(&base) {
                panic!("too many type arguments");
            }
        }

        Type { base, params }
    }

    fn arity(&self, base: &BaseType) -> usize {
        match base {
            BaseType::Decl(name) => {
                self.typedecls.get(name).unwrap().arity()
            }
            BaseType::Var(_) => 0,
            BaseType::Fun => 2,
            BaseType::Tuple(n) => *n,
            BaseType::List => 1,
            BaseType::Int => 0,
            BaseType::Float => 0,
            BaseType::Char => 0,
            BaseType::Bool => 0,
            BaseType::Unit => 0,
            BaseType::World => 0,
            BaseType::File => 0,
            BaseType::Never(_) => 0,
        }
    }

    fn dedup_pats<'a, I: Iterator<Item=&'a ast::Pat>>(&self, pats: I) {
        let mut used = HashSet::new();
        for pat in pats {
            match pat {
                ast::Pat::Var(name) => {
                    if !self.ctrsmap.contains_key(name) {
                        if name != "_" && !used.insert(name.clone()) {
                            panic!("binding already defined: {}", name);
                        }
                    }
                }
                ast::Pat::Cons(x, xs) => {
                    if x != "_" && !used.insert(x.clone()) {
                        panic!("binding already defined: {}", x);
                    }
                    if xs != "_" && !used.insert(xs.clone()) {
                        panic!("binding already defined: {}", xs);
                    }
                }
                ast::Pat::Tpl(names) => {
                    for name in names.iter() {
                        if name != "_" && !used.insert(name.clone()) {
                            panic!("binding already defined: {}", name);
                        }
                    }
                }
                ast::Pat::Ctr(_, names) => {
                    for name in names.iter() {
                        if name != "_" && !used.insert(name.clone()) {
                            panic!("binding already defined: {}", name);
                        }
                    }
                }
                _ => (),
            }
        }
    }

    fn load_pat(&mut self, pat: &ast::Pat, num: &mut usize) -> Pat {
        match pat {
            ast::Pat::Var(name) => {
                if name == "_" {
                    Pat::Loc(None)
                } else if self.ctrsmap.contains_key(name) {
                    Pat::Ctr(name.clone(), vec![])
                } else {
                    *num += 1;
                    Pat::Loc(Some(self.push_locvar(name)))
                }
            }
            ast::Pat::Ctr(ctr, names) => {
                if !self.ctrsmap.contains_key(ctr) {
                    panic!("no such constructor: {}", ctr);
                }
                let mut locs = Vec::new();
                for name in names.iter() {
                    if name == "_" {
                        locs.push(None);
                    } else {
                        *num += 1;
                        locs.push(Some(self.push_locvar(name)));
                    }
                }
                Pat::Ctr(ctr.clone(), locs)
            }
            ast::Pat::Cons(x, xs) => {
                let x = if x == "_" {
                    None
                } else {
                    *num += 1;
                    Some(self.push_locvar(x))
                };
                let xs = if xs == "_" {
                    None
                } else {
                    *num += 1;
                    Some(self.push_locvar(xs))
                };
                Pat::Cons(x, xs)
            }
            ast::Pat::Tpl(names) => {
                let mut locs = Vec::new();
                for name in names.iter() {
                    if name == "_" {
                        locs.push(None);
                    } else {
                        *num += 1;
                        locs.push(Some(self.push_locvar(name)));
                    }
                }
                Pat::Tpl(locs)
            }
            ast::Pat::Nil => Pat::Nil,
            ast::Pat::Unit => Pat::Unit,
        }
    }

    fn load_funcs(&mut self, funcs: &Vec<ast::FuncDecl>) {
        for ast::FuncDecl(name, ..) in funcs.iter() {
            if !self.funcnames.insert(name.clone()) {
                panic!("function already defined: {}", name);
            }
        }
        for ast::FuncDecl(name, args, body) in funcs.iter() {
            self.dedup_pats(args.iter());
            let mut newargs = Vec::new();
            let mut num = 0;
            for arg in args.iter() {
                newargs.push(self.load_pat(arg, &mut num));
            }
            let newbody = self.load_expr(body);
            self.funcdecls.push((name.clone(), Func(newargs, newbody)));
            for _ in 0..num {
                self.pop_locvar();
            }
        }
    }

    fn load_expr(&mut self, expr: &ast::Expr) -> Expr {
        match expr {
            ast::Expr::Var(name) => {
                if let Some(var) = self.get_locvar(name) {
                    Expr::Loc(var)
                } else if self.funcnames.contains(name) {
                    Expr::Fun(name.clone())
                } else {
                    panic!("name not found: {}", name)
                }
            }
            ast::Expr::Let(binds, body) => {
                self.dedup_pats(binds.iter().map(|(pat, _)| pat));
                let mut exprs = Vec::new();
                for (_, expr) in binds.iter() {
                    exprs.push(self.load_expr(expr));
                }
                let mut newbinds = Vec::new();
                let mut num = 0;
                for ((pat, _), expr) in zip(binds.iter(), exprs.into_iter()) {
                    let pat = self.load_pat(pat, &mut num);
                    newbinds.push((pat, expr));
                }
                let body = self.load_expr(body);
                for _ in 0..num {
                    self.pop_locvar();
                }
                Expr::Let(newbinds, body.into())
            }
            ast::Expr::Lam(args, body) => {
                self.dedup_pats(args.iter());
                let mut newargs = Vec::new();
                let mut num = 0;
                for arg in args.iter() {
                    newargs.push(self.load_pat(arg, &mut num));
                }
                let body = self.load_expr(body);
                for _ in 0..num {
                    self.pop_locvar();
                }
                Expr::Lam(newargs, body.into())
            }
            ast::Expr::If(cond, then, els) => {
                let cond = self.load_expr(cond).into();
                let then = self.load_expr(then).into();
                let els = self.load_expr(els).into();
                Expr::If(cond, then, els)
            }
            ast::Expr::App(fun, arg) => {
                let fun = self.load_expr(fun).into();
                let arg = self.load_expr(arg).into();
                Expr::App(fun, arg)
            }
            ast::Expr::Tpl(fields) => {
                let mut newfields = Vec::new();
                for field in fields.iter() {
                    let field = self.load_expr(field);
                    newfields.push(field);
                }
                Expr::Tpl(newfields)
            }
            ast::Expr::Int(i) => Expr::Int(*i),
            ast::Expr::Float(f) => Expr::Float(*f),
            ast::Expr::Char(c) => Expr::Char(*c),
            ast::Expr::Unit => Expr::Unit,
            ast::Expr::Nil => Expr::Nil,
            ast::Expr::True => Expr::True,
            ast::Expr::False => Expr::False,
            ast::Expr::World => Expr::World,
            ast::Expr::Error => Expr::Error,
            ast::Expr::Ops(..) => unreachable!(),
        }
    }
}

pub fn typecheck(prog: ast::Program) {
    let mut ctx = Context::new(&prog);
    ctx.load_aliases(&prog.aliasdecls);
    ctx.add_ctrs(&prog);
    ctx.load_typedecls(&prog.typedecls);
    ctx.load_funcs(&prog.funcdecls);

    for (name, func) in ctx.funcdecls.iter() {
        let mut inferer = Inferer::new(&mut ctx.currtype, &ctx.functypes, &ctx.ctrsmap);
        let inferred = inferer.infer_func(name, func);
        if let Some(declared) = ctx.functypes.get(name) {
            let mut map = HashMap::new();
            if !declared.subtype(&inferred, &mut map) {
                panic!("declared type doesn't match: {} & {}", declared, inferred);
            }
        } else {
            ctx.functypes.insert(name.clone(), inferred);
        }
    }

    for (name, typ) in ctx.functypes.iter() {
        println!("{} :: {};", name, typ);
    }
}

impl Type {
    fn free(&self, free: &mut HashSet<TypeVar>) {
        match &self.base {
            BaseType::Var(var) |
            BaseType::Never(var) => {
                free.insert(*var);
            }
            BaseType::Decl(_) |
            BaseType::Fun |
            BaseType::Tuple(_) |
            BaseType::List => {
                for param in self.params.iter() {
                    param.free(free);
                }
            }
            _ => (),
        }
    }

    fn subtype(&self, other: &Type, map: &mut HashMap<TypeVar, TypeVar>) -> bool {
        if self == other {
            return true;
        }
        match (&self.base, &other.base) {
            (BaseType::Var(selfvar), BaseType::Var(othervar)) => {
                if let Some(mapvar) = map.get(othervar) {
                    mapvar == selfvar
                } else {
                    map.insert(*othervar, *selfvar);
                    true
                }
            }
            (_, BaseType::Never(_)) => true,
            (BaseType::Never(_), _) => false,
            (_, BaseType::Var(_)) => true,
            (BaseType::Var(_), _) => false,
            _ => {
                if self.base == other.base && self.params.len() == other.params.len() {
                    for (selfp, otherp) in zip(self.params.iter(), other.params.iter()).rev() {
                        if !selfp.subtype(otherp, map) {
                            return false;
                        }
                    }
                    true
                } else {
                    false
                }
            }
        }
    }

    fn occurs(&self, var: TypeVar) -> bool {
        let mut free = HashSet::new();
        self.free(&mut free);
        free.contains(&var)
    }

    fn subst(&mut self, var: TypeVar, new: Type) {
        match &self.base {
            BaseType::Var(old) |
            BaseType::Never(old) => {
                if *old == var {
                    *self = new;
                }
            }
            BaseType::Decl(_) |
            BaseType::Fun |
            BaseType::Tuple(_) |
            BaseType::List => {
                for param in self.params.iter_mut() {
                    param.subst(var, new.clone());
                }
            }
            _ => (),
        }
    }

    fn inst(&mut self, tmap: &HashMap<TypeVar, Type>) {
        match &self.base {
            BaseType::Var(var) |
            BaseType::Never(var) => {
                if let Some(typ) = tmap.get(var) {
                    *self = typ.clone();
                }
            }
            BaseType::Decl(_) |
            BaseType::Fun |
            BaseType::Tuple(_) |
            BaseType::List => {
                for param in self.params.iter_mut() {
                    param.inst(tmap);
                }
            }
            _ => (),
        }
    }

    fn genr(&self, currtype: &mut u64) -> Type {
        let mut newtyp = self.clone();
        let mut free = HashSet::new();
        newtyp.free(&mut free);
        let tmap: HashMap<_, _> = free.into_iter().map(|var| {
            *currtype += 1;
            let newvar = Type {
                base: BaseType::Var(TypeVar(*currtype)),
                params: vec![],
            };
            (var, newvar)
        }).collect();
        newtyp.inst(&tmap);
        newtyp
    }
}

struct Inferer<'c> {
    currtype: &'c mut u64,
    functypes: &'c HashMap<String, Type>,
    ctrsmap: &'c HashMap<String, (Vec<Type>, Type)>,
    env: HashMap<LocVar, Type>,
}

impl<'c> Inferer<'c> {
    fn new(currtype: &'c mut u64, functypes: &'c HashMap<String, Type>, ctrsmap: &'c HashMap<String, (Vec<Type>, Type)>) -> Self {
        Self {
            currtype,
            functypes,
            ctrsmap,
            env: HashMap::new(),
        }
    }

    fn fresh(&mut self) -> Type {
        *self.currtype += 1;
        Type {
            base: BaseType::Var(TypeVar(*self.currtype)),
            params: vec![],
        }
    }

    fn envpush(&mut self, loc: Option<LocVar>, typ: Type) {
        if let Some(loc) = loc {
            self.env.insert(loc, typ);
        }
    }

    fn envpop(&mut self, loc: &Option<LocVar>) {
        if let Some(loc) = loc {
            self.env.remove(loc);
        }
    }

    fn envget(&mut self, loc: &LocVar) -> Type {
        self.env.get(loc).unwrap().clone()
    }

    fn ctxget(&mut self, name: &str) -> Option<Type> {
        if let Some(typ) = self.functypes.get(name) {
            Some(typ.genr(self.currtype))
        } else {
            None
        }
    }

    fn infer_pat(&mut self, pat: &Pat) -> Type {
        match pat {
            Pat::Loc(loc) => {
                let typ = self.fresh();
                self.envpush(*loc, typ.clone());
                typ
            }
            Pat::Ctr(name, locs) => {
                let (mut tfields, mut tout) = self.ctrsmap.get(name).unwrap().clone();
                if locs.len() != tfields.len() {
                    panic!("wrong number of fields in pattern: {}", name);
                }
                let mut free = HashSet::new();
                tout.free(&mut free);
                let mut tmap = HashMap::new();
                for told in free.into_iter() {
                    tmap.insert(told, self.fresh());
                }
                tout.inst(&tmap);
                for (loc, mut tfield) in zip(locs.iter(), tfields.into_iter()) {
                    tfield.inst(&tmap);
                    self.envpush(*loc, tfield);
                }
                tout
            }
            Pat::Tpl(locs) => {
                let mut typs = Vec::new();
                for loc in locs.iter() {
                    let typ = self.fresh();
                    self.envpush(*loc, typ.clone());
                    typs.push(typ);
                }
                Type { base: BaseType::Tuple(locs.len()), params: typs }
            }
            Pat::Cons(x, xs) => {
                let tx = self.fresh();
                self.envpush(*x, tx.clone());
                let txs = Type { base: BaseType::List, params: vec![tx] };
                self.envpush(*xs, txs.clone());
                txs
            }
            Pat::Nil => Type { base: BaseType::List, params: vec![] },
            Pat::Unit => Type { base: BaseType::Unit, params: vec![] },
        }
    }

    fn envpoppat(&mut self, pat: &Pat) {
        match pat {
            Pat::Loc(loc) => {
                self.envpop(loc);
            }
            Pat::Ctr(_, locs) => {
                for loc in locs.iter() {
                    self.envpop(loc);
                }
            }
            Pat::Tpl(locs) => {
                for loc in locs.iter() {
                    self.envpop(loc);
                }
            }
            Pat::Cons(x, xs) => {
                self.envpop(x);
                self.envpop(xs);
            }
            _ => (),
        }
    }

    fn infer_func(&mut self, name: &str, func: &Func) -> Type {
        let mut constrs = VecDeque::new();
        let Func(args, body) = func;
        let mut targs = Vec::new();
        for pat in args.iter() {
            let targ = self.infer_pat(pat);
            targs.push(targ);
        }
        let tbody = self.infer(&mut constrs, body);
        for pat in args.iter() {
            self.envpoppat(pat);
        }
        let mut tfun = tbody;
        for targ in targs.into_iter().rev() {
            tfun = Type { base: BaseType::Fun, params: vec![targ, tfun] };
        }
        if let Some(tdecl) = self.ctxget(name) {
            constrs.push_back((tdecl, tfun.clone(), false));
        }

        Solver::new(constrs, &mut tfun).digest();
        tfun
    }

    fn infer(&mut self, constrs: &mut VecDeque<(Type, Type, bool)>, expr: &Expr) -> Type {
        match expr {
            Expr::Fun(name) => {
                if let Some(typ) = self.ctxget(name) {
                    typ
                } else {
                    panic!("type for function not declared or yet inferred: {}", name)
                }
            }
            Expr::Loc(var) => self.envget(var),
            Expr::App(fun, arg) => {
                let tfun = self.infer(constrs, fun);
                let targ = self.infer(constrs, arg);
                let tres = self.fresh();
                constrs.push_back((tfun, Type { base: BaseType::Fun, params: vec![targ, tres.clone()] }, false));
                tres
            }
            Expr::Let(binds, body) => {
                let mut tbinds = Vec::new();
                for (_, bind) in binds.iter() {
                    let mut letconstrs = VecDeque::new();
                    let mut tbind = self.infer(&mut letconstrs, bind);
                    constrs.append(&mut letconstrs.clone());
                    Solver::new(letconstrs, &mut tbind).digest();
                    tbinds.push(tbind);
                }
                for ((pat, _), tbind) in zip(binds.iter(), tbinds.into_iter()) {
                    let tpat = self.infer_pat(pat);
                    constrs.push_back((tpat, tbind, false));
                }
                let tbody = self.infer(constrs, body);
                for (pat, _) in binds.iter() {
                    self.envpoppat(pat);
                }
                tbody
            }
            Expr::Lam(args, body) => {
                let mut targs = Vec::new();
                for pat in args.iter() {
                    let targ = self.infer_pat(pat);
                    targs.push(targ);
                }
                let tbody = self.infer(constrs, body);
                for pat in args.iter() {
                    self.envpoppat(pat);
                }
                let mut tfun = tbody;
                for targ in targs.into_iter().rev() {
                    tfun = Type { base: BaseType::Fun, params: vec![targ, tfun] };
                }
                tfun
            }
            Expr::If(cond, then, els) => {
                let tcond = self.infer(constrs, cond);
                let tthen = self.infer(constrs, then);
                let tels = self.infer(constrs, els);
                constrs.push_back((tcond, Type { base: BaseType::Bool, params: vec![] }, false));
                constrs.push_back((tthen.clone(), tels, true));
                tthen
            }
            Expr::Tpl(fields) => {
                let mut tfields = Vec::new();
                for field in fields.iter() {
                    let tfield = self.infer(constrs, field);
                    tfields.push(tfield);
                }
                Type { base: BaseType::Tuple(fields.len()), params: tfields }
            }
            Expr::Int(_) => Type { base: BaseType::Int, params: vec![] },
            Expr::Float(_) => Type { base: BaseType::Float, params: vec![] },
            Expr::Char(_) => Type { base: BaseType::Char, params: vec![] },
            Expr::Unit => Type { base: BaseType::Unit, params: vec![] },
            Expr::Nil => Type { base: BaseType::List, params: vec![self.fresh()] },
            Expr::True => Type { base: BaseType::Bool, params: vec![] },
            Expr::False => Type { base: BaseType::Bool, params: vec![] },
            Expr::World => Type { base: BaseType::World, params: vec![] },
            Expr::Error => {
                *self.currtype += 1;
                Type {
                    base: BaseType::Never(TypeVar(*self.currtype)),
                    params: vec![],
                }
            }
        }
    }
}

struct Solver<'t> {
    constrs: VecDeque<(Type, Type, bool)>,
    target: &'t mut Type,
}

impl<'t> Solver<'t> {
    fn new(constrs: VecDeque<(Type, Type, bool)>, target: &'t mut Type) -> Self {
        Self {
            constrs,
            target,
        }
    }

    fn bind(&mut self, var: TypeVar, typ: Type) {
        if let BaseType::Var(other) = &typ.base && var == *other {
            return;
        }
        if let BaseType::Never(other) = &typ.base && var == *other {
            return;
        }
        if typ.occurs(var) {
            panic!("recursive type: {} = {}", Type { base: BaseType::Var(var), params: vec![] }, typ);
        }
        for (t1, t2, _) in self.constrs.iter_mut() {
            t1.subst(var, typ.clone());
            t2.subst(var, typ.clone());
        }
        self.target.subst(var, typ);
    }

    fn constr(&mut self, t1: Type, t2: Type, pll: bool) {
        if t1 == t2 {
            return;
        }
        match (&t1.base, &t2.base) {
            (BaseType::Never(_), BaseType::Var(var)) if !pll => self.bind(*var, t1),
            (BaseType::Var(var), BaseType::Never(_)) if !pll => self.bind(*var, t2),
            (BaseType::Never(var), _) => self.bind(*var, t2),
            (_, BaseType::Never(var)) => self.bind(*var, t1),
            (BaseType::Var(var), _) => self.bind(*var, t2),
            (_, BaseType::Var(var)) => self.bind(*var, t1),
            _ => {
                if t1.base == t2.base && t1.params.len() == t2.params.len() {
                    for (p1, p2) in zip(t1.params.into_iter(), t2.params.into_iter()).rev() {
                        self.constrs.push_front((p1, p2, pll));
                    }
                } else {
                    panic!("types don't match: {} & {}", t1, t2);
                }
            }
        }
    }

    fn digest(mut self) {
        while let Some((t1, t2, pll)) = self.constrs.pop_front() {
            self.constr(t1, t2, pll);
        }
    }
}

impl std::fmt::Display for Type {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> Result<(), std::fmt::Error> {
        match &self.base {
            BaseType::Var(k) => write!(f, "t{}", k.0),
            BaseType::Decl(name) => {
                write!(f, "{}", name)?;
                for param in self.params.iter() {
                    if let BaseType::Fun = &param.base {
                        write!(f, " ({})", param)?;
                    } else if let BaseType::Decl(_) = &param.base && param.params.len() > 0 {
                        write!(f, " ({})", param)?;
                    } else {
                        write!(f, " {}", param)?;
                    }
                }
                Ok(())
            }
            BaseType::Fun => {
                if let BaseType::Fun = &self.params[0].base {
                    write!(f, "({}) -> {}", self.params[0], self.params[1])
                } else {
                    write!(f, "{} -> {}", self.params[0], self.params[1])
                }
            }
            BaseType::Tuple(_) => {
                write!(f, "({}", self.params[0])?;
                for param in self.params.iter().skip(1) {
                    write!(f, ", {}", param)?;
                }
                write!(f, ")")
            }
            BaseType::List => write!(f, "[{}]", self.params[0]),
            BaseType::Int => write!(f, "int"),
            BaseType::Float => write!(f, "float"),
            BaseType::Char => write!(f, "char"),
            BaseType::Bool => write!(f, "bool"),
            BaseType::Unit => write!(f, "()"),
            BaseType::World => write!(f, "#world"),
            BaseType::File => write!(f, "file"),
            BaseType::Never(_) => write!(f, "never"),
        }
    }
}

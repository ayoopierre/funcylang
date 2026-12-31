use std::collections::{HashMap, HashSet, VecDeque};
use std::iter::zip;

use vecmap::VecMap;

use crate::ast;
use crate::hir;
use crate::err::CompileError;

#[derive(Clone, Debug)]
struct TypeDecl {
    kind: Kind,
    #[allow(unused)] // TODO
    nwtp: bool,
}

#[derive(Clone, Debug)]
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

#[derive(Clone, Debug)]
struct PolyType {
    quants: Vec<ClassQuant>,
    typ: Type,
}

#[derive(Clone, PartialEq, Eq, Hash, Debug)]
struct ClassQuant(String, TypeVar);

#[derive(Clone, Debug)]
struct Class {
    #[allow(unused)] // TODO
    parents: HashSet<String>,
    methods: Vec<String>,
    kind: Kind,
}

#[derive(Clone, Debug)]
struct Inst {
    quants: Vec<ClassQuant>,
    methods: Vec<Func>,
}

#[derive(Clone, PartialEq, Eq, Hash, Debug)]
struct Type {
    base: BaseType,
    args: Vec<Type>,
}

#[derive(Clone, PartialEq, Eq, Hash, Debug)]
enum BaseType {
    Var(TypeVar),
    Decl(String),
    Func,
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

#[derive(Clone, Debug)]
struct Func {
    args: Vec<LclVar>,
    body: TExpr,
}

#[derive(Clone, Debug)]
struct TExpr {
    expr: Expr,
    typ: Option<Type>,
}

#[derive(Clone, Debug)]
enum Expr {
    Fun(String),
    Lcl(LclVar),
    Blt(String),

    App(Box<TExpr>, Box<TExpr>),
    Let(Pat, Box<TExpr>, Box<TExpr>),
    Match(Box<TExpr>, Vec<(Pat, TExpr)>),
    If(Box<TExpr>, Box<TExpr>, Box<TExpr>),
    Lam(Vec<LclVar>, Box<TExpr>),
    Tpl(Vec<TExpr>),

    Pack(u32, usize),
    I32(i32),
    I64(i64),
    F32(f32),
    F64(f64),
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
    Lcl(LclVar, Option<Type>),
    Ctr(String, Vec<(LclVar, Option<Type>)>),
    Tpl(Vec<(LclVar, Option<Type>)>),
    Cons(LclVar, Option<Type>, LclVar, Option<Type>),
    Nil,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
struct KindVar(u64);

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
struct TypeVar(u64);

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
struct LclVar(u64);

struct Context {
    aliases: VecMap<String, TypeAlias>,
    types: VecMap<String, TypeDecl>,
    ctrsmap: HashMap<String, (Type, Vec<Type>, usize, bool)>,
    classes: VecMap<String, Class>,
    instmap: Vec<(String, Type, Inst)>,

    functypes: VecMap<String, Option<PolyType>>,
    funcs: VecMap<String, Func>,

    varmap: HashMap<String, (TypeVar, Kind, bool)>,
    lclstack: Vec<(String, LclVar)>,
    lclmap: HashMap<LclVar, Type>,

    currtype: u64,
    currkind: u64,
    currlcl: u64,
}

pub fn typecheck(prog: &ast::Program, pkinds: bool, ptypes: bool) -> Result<hir::Program, CompileError> {
    let mut ctx = Context {
        aliases: VecMap::new(),
        types: VecMap::new(),
        ctrsmap: HashMap::new(),
        classes: VecMap::new(),
        instmap: Vec::new(),
        functypes: VecMap::new(),
        funcs: VecMap::new(),
        varmap: HashMap::new(),
        lclstack: Vec::new(),
        lclmap: HashMap::new(),
        currtype: 0,
        currkind: 0,
        currlcl: 0,
    };

    ctx.load_cons();
    ctx.load_typeconstrs(prog)?;
    ctx.load_classes(prog)?;
    ctx.load_insts(prog)?;
    ctx.load_typedecls(prog)?;
    ctx.load_funcs(prog)?;
    ctx.load_methods(prog)?;

    ctx.transform_lets();

    if pkinds {
        for (name, typdecl) in ctx.types.iter() {
            eprintln!("{} :: {}", name, typdecl.kind);
        }
        for (name, alias) in ctx.aliases.iter() {
            eprintln!("{} :: {}", name, alias.kind);
        }
        for (name, class) in ctx.classes.iter() {
            eprintln!("{} :: {}", name, class.kind);
        }
    }

    if ptypes {
        for (name, typ) in ctx.functypes.iter() {
            eprintln!("{} :: {}", name, typ.as_ref().unwrap());
        }
    }


    let newfuncs = ctx.template()?;
    let prog = ctx.emit_program(newfuncs);
    Ok(prog)
}

impl Context {
    fn load_cons(&mut self) {
        let constyp =
            Type { base: BaseType::Func, args: vec![
                Type { base: BaseType::Var(TypeVar(0)), args: vec![] },
                Type { base: BaseType::Func, args: vec![
                    Type { base: BaseType::List, args: vec![
                        Type { base: BaseType::Var(TypeVar(0)), args: vec![] },
                    ] },
                    Type { base: BaseType::List, args: vec![
                        Type { base: BaseType::Var(TypeVar(0)), args: vec![] },
                    ] },
                ] },
            ] };
        let consfun =
            Func {
                args: vec![LclVar(0), LclVar(1)],
                body: TExpr {
                    expr: Expr::App(
                        TExpr {
                            expr: Expr::App(
                                TExpr {
                                    expr: Expr::Pack(1, 2),
                                    typ: Some(constyp.clone()),
                                }.into(),
                                TExpr {
                                    expr: Expr::Lcl(LclVar(0)),
                                    typ: Some(Type { base: BaseType::Var(TypeVar(0)), args: vec![] }),
                                }.into()),
                            typ: None,
                        }.into(),
                        TExpr {
                            expr: Expr::Lcl(LclVar(1)),
                            typ: Some(Type { base: BaseType::List, args: vec![
                                Type { base: BaseType::Var(TypeVar(0)), args: vec![] },
                            ] }),
                        }.into()),
                    typ: Some(Type { base: BaseType::List, args: vec![
                        Type { base: BaseType::Var(TypeVar(0)), args: vec![] },
                    ] }),
                },
            };
        self.functypes.insert(":".into(), Some(PolyType { typ: constyp, quants: vec![] }));
        self.funcs.insert(":".into(), consfun);
        self.currlcl = 1;
    }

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
                    let ast::DataDecl(data, args, ctrs) = data;

                    let mut ktype = Kind::Var(self.next_kindvar());
                    self.types.insert(data.name.clone(), TypeDecl { kind: ktype.clone(), nwtp: false });

                    let mut kargs = Vec::new();
                    let mut targs = Vec::new();
                    for arg in args.iter() {
                        let (var, karg) = self.varmap_add(arg)?;
                        kargs.push(karg);
                        targs.push(Type { base: BaseType::Var(var), args: vec![] });
                    }

                    let mut constraints = VecDeque::new();
                    for ast::Ctr(_, fields) in ctrs.iter() {
                        for field in fields.iter() {
                            let kfield = self.infer_kind(&mut constraints, field, true, false)?;
                            constraints.push_back((kfield, Kind::Star));
                        }
                    }

                    let mut ktypeargs = Kind::Star;
                    for karg in kargs.into_iter().rev() {
                        ktypeargs = Kind::Arrow(karg.into(), ktypeargs.into());
                    }
                    constraints.push_back((ktype.clone(), ktypeargs));

                    KindSolver::new(constraints, Some(&mut ktype)).digest()
                        .map_err(|e| CompileError::Context(data.loc, "data definition", e.into()))?;
                    self.types.get_mut(&data.name).unwrap().kind = ktype;

                    let refut = ctrs.len() > 1;
                    let tdata = Type {
                        base: BaseType::Decl(data.name.clone()),
                        args: targs,
                    };
                    for (i, ast::Ctr(ctr, fields)) in ctrs.iter().enumerate() {
                        let mut tout = tdata.clone();
                        let mut tfields = Vec::new();
                        for field in fields.iter().rev() {
                            let tfield = self.load_type(field, true)?;
                            tfields.push(tfield.clone());
                            tout = Type {
                                base: BaseType::Func,
                                args: vec![tfield, tout],
                            };
                        }
                        let polytyp = PolyType {
                            typ: tout.clone(),
                            quants: vec![],
                        };
                        if self.functypes.insert(ctr.name.clone(), Some(polytyp)).is_some() {
                            return Err(CompileError::FuncExists(ctr.loc, ctr.name.clone()));
                        }
                        tfields.reverse();
                        let mut args = Vec::new();
                        let mut body = TExpr {
                            expr: Expr::Pack(i as u32, fields.len()),
                            typ: Some(tout),
                        };
                        for tfield in tfields.iter() {
                            let lcl = self.next_lclvar();
                            args.push(lcl);
                            body = TExpr {
                                expr: Expr::App(
                                    body.into(),
                                    TExpr {
                                        expr: Expr::Lcl(lcl),
                                        typ: Some(tfield.clone()),
                                    }.into(),
                                ),
                                typ: None,
                            };
                        }
                        body.typ = Some(tdata.clone());
                        self.funcs.insert(ctr.name.clone(), Func { args, body });
                        self.ctrsmap.insert(ctr.name.clone(), (tdata.clone(), tfields, i, refut));
                    }
                }
                ast::TypeConstr::Nwtp(nwtp) => {
                    let ast::NwtpDecl(nwtp, args, ctr, field) = nwtp;

                    let mut kargs = Vec::new();
                    let mut targs = Vec::new();
                    for arg in args.iter() {
                        let (var, karg) = self.varmap_add(arg)?;
                        kargs.push(karg);
                        targs.push(Type { base: BaseType::Var(var), args: vec![] });
                    }

                    let mut constraints = VecDeque::new();
                    let kfield = self.infer_kind(&mut constraints, field, true, false)?;
                    constraints.push_back((kfield, Kind::Star));

                    let mut ktype = Kind::Star;
                    for karg in kargs.into_iter().rev() {
                        ktype = Kind::Arrow(karg.into(), ktype.into());
                    }

                    KindSolver::new(constraints, Some(&mut ktype)).digest()
                        .map_err(|e| CompileError::Context(nwtp.loc, "newtype definition", e.into()))?;
                    self.types.insert(nwtp.name.clone(), TypeDecl { kind: ktype, nwtp: true });

                    let tnwtp = Type {
                        base: BaseType::Decl(nwtp.name.clone()),
                        args: targs,
                    };
                    let tfield = self.load_type(field, true)?;
                    let tout = Type {
                        base: BaseType::Func,
                        args: vec![tfield.clone(), tnwtp.clone()],
                    };
                    let polytyp = PolyType {
                        typ: tout,
                        quants: vec![],
                    };
                    if self.functypes.insert(ctr.name.clone(), Some(polytyp)).is_some() {
                        return Err(CompileError::FuncExists(ctr.loc, ctr.name.clone()));
                    }
                    self.ctrsmap.insert(ctr.name.clone(), (tnwtp, vec![tfield], 0, false));
                }
                ast::TypeConstr::Alias(alias) => {
                    let ast::AliasDecl(alias, args, body) = alias;

                    let mut kargs = Vec::new();
                    let mut varargs = Vec::new();
                    for arg in args.iter() {
                        let (var, karg) = self.varmap_add(arg)?;
                        kargs.push(karg);
                        varargs.push(var);
                    }

                    let mut constraints = VecDeque::new();
                    let kbody = self.infer_kind(&mut constraints, body, true, false)?;

                    let mut ktype = kbody;
                    for karg in kargs.into_iter().rev() {
                        ktype = Kind::Arrow(karg.into(), ktype.into());
                    }

                    KindSolver::new(constraints, Some(&mut ktype)).digest()
                        .map_err(|e| CompileError::Context(alias.loc, "type alias definition", e.into()))?;

                    let body = self.load_type(body, true)?;
                    self.aliases.insert(alias.name.clone(), TypeAlias { kind: ktype, args: varargs, body });
                }
            }
            self.varmap.clear();
        }
        Ok(())
    }

    fn load_classes(&mut self, prog: &ast::Program) -> Result<(), CompileError> {
        for cls in prog.classdecls.iter() {
            let ast::ClassDecl(quants, cls, var, astmethods) = cls;
            let mut constraints = VecDeque::new();

            let (clsvar, mut kcls) = self.varmap_add(&var)?;

            let mut parents = HashSet::new();
            for ast::ClassQuant(ident, var) in quants.iter() {
                let cls = self.classes.get(&ident.name)
                    .ok_or(CompileError::ClassNotFound(ident.loc, ident.name.clone()))?;
                parents.insert(ident.name.clone());
                let kcls = cls.kind.clone();
                let (_, kvar) = self.varmap_get(&var)?;
                constraints.push_back((kcls, kvar));
            }

            for ast::MethodDecl(_, tmethod) in astmethods.iter() {
                let kmethod = self.infer_kind(&mut constraints, tmethod, false, false)?;
                constraints.push_back((kmethod, Kind::Star));
                self.varmap_halfclear();
            }

            KindSolver::new(constraints, Some(&mut kcls)).digest()
                .map_err(|e| CompileError::Context(cls.loc, "class definition", e.into()))?;

            let mut methods = Vec::new();
            for ast::MethodDecl(method, tmethod) in astmethods.iter() {
                let tmethod = self.load_type(tmethod, false)?;
                let quant = ClassQuant(cls.name.clone(), clsvar);
                let polytyp = PolyType {
                    typ: tmethod,
                    quants: vec![quant],
                };
                if self.functypes.insert(method.name.clone(), Some(polytyp)).is_some() {
                    return Err(CompileError::FuncExists(method.loc, method.name.clone()));
                }
                methods.push(method.name.clone());
                self.varmap_halfclear();
            }

            if self.classes.insert(cls.name.clone(), Class { kind: kcls, parents, methods }).is_some() {
                return Err(CompileError::ClassExists(cls.loc, cls.name.clone()));
            }
            self.varmap.clear();
        }
        Ok(())
    }

    fn load_insts(&mut self, prog: &ast::Program) -> Result<(), CompileError> {
        for inst in prog.instdecls.iter() {
            let ast::InstDecl(astquants, cls, typ, _) = inst;
            let mut constraints = VecDeque::new();

            let instcls = self.classes.get(&cls.name)
                .ok_or(CompileError::ClassNotFound(cls.loc, cls.name.clone()))?;
            let kcls = instcls.kind.clone();
            let ktyp = self.infer_kind(&mut constraints, typ, false, true)?;
            constraints.push_back((kcls, ktyp));

            let mut quants = Vec::new();
            for ast::ClassQuant(cls, var) in astquants.iter() {
                let quantcls = self.classes.get(&cls.name)
                    .ok_or(CompileError::ClassNotFound(cls.loc, cls.name.clone()))?;
                let kcls = quantcls.kind.clone();
                let (tvar, kvar) = self.varmap_get(&var)?;
                quants.push(ClassQuant(cls.name.clone(), tvar));
                constraints.push_back((kcls, kvar));
            }

            KindSolver::new(constraints, None).digest()
                .map_err(|e| CompileError::Context(cls.loc, "instance definition", e.into()))?;

            let typ = self.load_type(typ, true)?;
            let inst = Inst { quants, methods: vec![] };
            self.instmap.push((cls.name.clone(), typ, inst));
            self.varmap.clear();
        }
        Ok(())
    }

    fn load_methods(&mut self, prog: &ast::Program) -> Result<(), CompileError> {
        for (i, inst) in prog.instdecls.iter().enumerate() {
            let ast::InstDecl(_, clsname, _, astmethods) = inst;
            let instcls = self.classes.get(&clsname.name).unwrap();
            let mnames = instcls.methods.clone();

            let mut methodsmap: HashMap<String, Func> = HashMap::new();
            for ast::FuncDecl(ident, args, body) in astmethods.iter() {
                if !mnames.contains(&ident.name) {
                    return Err(CompileError::MethodExtra(ident.name.clone()))
                        .map_err(|e| CompileError::Context(clsname.loc, "instance definition", e.into()))?;
                }

                let mut patargs = Vec::new();
                let mut num = 0;
                for pat in args.iter() {
                    patargs.push(self.load_pat(pat, &mut num, true)?);
                }
                let mut body = self.load_expr(body)?;
                self.lclstack_pop(num);

                let mut args = Vec::new();
                for pat in patargs.into_iter().rev() {
                    if let Pat::Lcl(var, _) = pat {
                        args.push(var);
                    } else {
                        let var = self.next_lclvar();
                        args.push(var);
                        body = Expr::Let(pat, Expr::Lcl(var).into(), body.into()).into();
                    }
                }
                args.reverse();

                let mut constraints = VecDeque::new();
                let mut quants = Vec::new();
                let mut targs = Vec::new();
                for arg in args.iter() {
                    let targ = self.next_type();
                    self.lclmap_add(*arg, targ.clone());
                    targs.push(targ);
                }
                let mut tfun = self.infer_type(&mut body, &mut constraints, &mut quants, "")
                    .map_err(|e| CompileError::Context(ident.loc, "function", e.into()))?;
                for targ in targs.into_iter().rev() {
                    tfun = Type { base: BaseType::Func, args: vec![targ, tfun] };
                }

                let mut insts = Vec::new();
                TypeSolver::new(constraints, &mut quants, &mut insts, &mut tfun, Some(&mut body)).digest()
                    .map_err(|e| CompileError::Context(ident.loc, "function", e.into()))?;
                for (cls, typ) in insts.iter() {
                    self.resolve_inst(cls, typ, &mut quants)
                        .map_err(|e| CompileError::Context(ident.loc, "function", e.into()))?;
                }
                dedup_quants(&mut quants);

                // check ({quants} => tfun) against type declared in class
                let declared = self.functypes.get(&ident.name).unwrap().as_ref().unwrap();
                let PolyType { quants: mut qdeclared, typ: mut tdeclared } = declared.clone();
                let (_, tinst, inst) = &self.instmap[i];
                let ClassQuant(_, var) = qdeclared[0];
                tdeclared.subst(var, tinst);
                qdeclared = inst.quants.clone();

                let mut free = Vec::new();
                tdeclared.free(&mut free);
                for var in free.into_iter() {
                    let newvar = self.next_typevar();
                    let new = Type { base: BaseType::Var(newvar), args: vec![] };
                    tdeclared.subst(var, &new);
                    for ClassQuant(_, quant) in qdeclared.iter_mut() {
                        if *quant == var {
                            *quant = newvar;
                        }
                    }
                }

                let mut map = HashMap::new();
                if !tdeclared.subtype(&tfun, &mut map) {
                    return Err(CompileError::Type(format!("inferred type for function '{}' doesn't match class declaration ({}) & ({})", ident.name, tfun, tdeclared)))
                        .map_err(|e| CompileError::Context(clsname.loc, "instance definition", e.into()));
                }
                let mut subquants = Vec::new();
                for ClassQuant(cls, var) in quants.iter() {
                    if let Some(typ) = map.get(var) {
                        if let BaseType::Var(mapvar) = typ.base && typ.args.len() == 0 {
                            subquants.push(ClassQuant(cls.clone(), mapvar));
                        } else {
                            self.resolve_inst(cls, typ, &mut subquants)
                                .map_err(|e| CompileError::Context(ident.loc, "function", e.into()))?;
                        }
                    }
                }
                dedup_quants(&mut subquants);
                for quant in subquants.into_iter() {
                    if !qdeclared.contains(&quant) {
                        let ClassQuant(cls, var) = quant;
                        return Err(CompileError::QuantExtra(format!("{} {}", cls, var)))
                            .map_err(|e| CompileError::Context(clsname.loc, "instance definition", e.into()))?;
                    }
                }

                let func = Func { args, body };
                if methodsmap.insert(ident.name.clone(), func).is_some() {
                    return Err(CompileError::MethodExists(ident.name.clone()))
                        .map_err(|e| CompileError::Context(clsname.loc, "instance definition", e.into()))?;
                }
                self.lclmap.clear();
            }

            let mut methods = Vec::new();
            for mname in mnames.iter() {
                let method = methodsmap.remove(mname)
                    .ok_or(CompileError::MethodNotFound(mname.clone()))
                    .map_err(|e| CompileError::Context(clsname.loc, "instance definition", e.into()))?;
                methods.push(method);
            }
            let (_, _, inst) = &mut self.instmap[i];
            inst.methods = methods;
        }
        Ok(())
    }

    fn load_typedecls(&mut self, prog: &ast::Program) -> Result<(), CompileError> {
        for ast::FuncDecl(ident, ..) in prog.funcdecls.iter() {
            if self.functypes.insert(ident.name.clone(), None).is_some() {
                return Err(CompileError::FuncExists(ident.loc, ident.name.clone()));
            }
        }
        for typedecl in prog.typedecls.iter() {
            let ast::TypeDecl(ident, polytyp) = typedecl;
            let ast::PolyType(astquants, tfunc) = polytyp;
            let mut constraints = VecDeque::new();

            let kfunc = self.infer_kind(&mut constraints, tfunc, false, true)?;
            constraints.push_back((kfunc, Kind::Star));

            let mut quants = Vec::new();
            for ast::ClassQuant(ident, var) in astquants.iter() {
                let cls = self.classes.get(&ident.name)
                    .ok_or(CompileError::ClassNotFound(ident.loc, ident.name.clone()))?;
                let kcls = cls.kind.clone();
                let (var, kvar) = self.varmap_get(&var)?;
                quants.push(ClassQuant(ident.name.clone(), var));
                constraints.push_back((kcls, kvar));
            }

            KindSolver::new(constraints, None).digest()
                .map_err(|e| CompileError::Context(ident.loc, "type declaration", e.into()))?;

            let typ = self.load_type(tfunc, false)?;
            let polytyp = PolyType { quants, typ };
            if let Some(functype) = self.functypes.get_mut(&ident.name) {
                if functype.is_some() {
                    return Err(CompileError::TypeDeclared(ident.loc, ident.name.clone()));
                }
                *functype = Some(polytyp);
            } else {
                return Err(CompileError::FuncNotFound(ident.loc, ident.name.clone()));
            }
            self.varmap.clear();
        }
        Ok(())
    }

    fn load_funcs(&mut self, prog: &ast::Program) -> Result<(), CompileError> {
        for func in prog.funcdecls.iter() {
            let ast::FuncDecl(ident, args, body) = func;
            let name = ident.name.clone();

            let mut patargs = Vec::new();
            let mut num = 0;
            for pat in args.iter() {
                patargs.push(self.load_pat(pat, &mut num, true)?);
            }
            let mut body = self.load_expr(body)?;
            self.lclstack_pop(num);

            let mut args = Vec::new();
            for pat in patargs.into_iter().rev() {
                if let Pat::Lcl(var, _) = pat {
                    args.push(var);
                } else {
                    let var = self.next_lclvar();
                    args.push(var);
                    body = Expr::Let(pat, Expr::Lcl(var).into(), body.into()).into();
                }
            }
            args.reverse();

            let mut constraints = VecDeque::new();
            let mut quants = Vec::new();
            let mut targs = Vec::new();
            for arg in args.iter() {
                let targ = self.next_type();
                self.lclmap_add(*arg, targ.clone());
                targs.push(targ);
            }

            let mut tempfun = self.next_type();
            for targ in targs.iter().rev() {
                tempfun = Type { base: BaseType::Func, args: vec![targ.clone(), tempfun] };
            }

            let polytyp = self.functypes.get_mut(&name).unwrap();
            let declared = polytyp.take();
            *polytyp = Some(PolyType { quants: vec![], typ: tempfun.clone() });

            let mut tfun = self.infer_type(&mut body, &mut constraints, &mut quants, &name)
                .map_err(|e| CompileError::Context(ident.loc, "function", e.into()))?;
            for targ in targs.into_iter().rev() {
                tfun = Type { base: BaseType::Func, args: vec![targ, tfun] };
            }
            constraints.push_back((tfun.clone(), tempfun));

            let mut insts = Vec::new();
            TypeSolver::new(constraints, &mut quants, &mut insts, &mut tfun, Some(&mut body)).digest()
                .map_err(|e| CompileError::Context(ident.loc, "function", e.into()))?;
            for (cls, typ) in insts.iter() {
                self.resolve_inst(cls, typ, &mut quants)
                    .map_err(|e| CompileError::Context(ident.loc, "function", e.into()))?;
            }
            dedup_quants(&mut quants);

            if let Some(declared) = declared {
                let tdeclared = &declared.typ;
                let mut map = HashMap::new();
                if !tdeclared.subtype(&tfun, &mut map) {
                    return Err(CompileError::Type(format!("declared type doesn't match inferred ({}) & ({})", tdeclared, tfun)))
                        .map_err(|e| CompileError::Context(ident.loc, "function", e.into()));
                }
                let mut subquants = Vec::new();
                for ClassQuant(cls, var) in quants.iter() {
                    if let Some(typ) = map.get(var) {
                        if let BaseType::Var(mapvar) = typ.base && typ.args.len() == 0 {
                            subquants.push(ClassQuant(cls.clone(), mapvar));
                        } else {
                            self.resolve_inst(cls, typ, &mut subquants)
                                .map_err(|e| CompileError::Context(ident.loc, "function", e.into()))?;
                        }
                    }
                }
                dedup_quants(&mut subquants);
                for quant in subquants.into_iter() {
                    if !declared.quants.contains(&quant) {
                        return Err(CompileError::QuantMissing(quant.to_string(), declared.to_string()))
                            .map_err(|e| CompileError::Context(ident.loc, "function", e.into()));
                    }
                }
                let polytyp = self.functypes.get_mut(&name).unwrap();

                // specialize body
                let mut constraints = VecDeque::new();
                let mut quants = Vec::new();
                let mut insts = Vec::new();
                constraints.push_back((tfun.clone(), tdeclared.clone()));
                TypeSolver::new(constraints, &mut quants, &mut insts, &mut tfun, Some(&mut body)).digest().unwrap();
                if quants.len() != 0 || insts.len() != 0 {
                    panic!(); // TODO check if ever panics
                }

                *polytyp = Some(declared);
            } else {
                let polytyp = self.functypes.get_mut(&name).unwrap();
                *polytyp = Some(PolyType { quants, typ: tfun });
            }

            let func = Func { args, body };
            self.funcs.insert(name, func);
            self.lclmap.clear();
        }
        Ok(())
    }

    fn resolve_inst(&self, cls: &str, typ: &Type, quants: &mut Vec<ClassQuant>) -> Result<(), CompileError> {
        let mut matches = self.instmap.iter().filter_map(|inst| {
            let (instcls, insttyp, inst) = inst;
            let mut map = HashMap::new();
            if cls == instcls && typ.subtype(insttyp, &mut map) {
                Some((inst, map))
            } else {
                None
            }
        });
        let (inst, map) = matches.next()
            .ok_or(CompileError::InstanceNotFound(format!("{} ({})", cls, typ)))?;
        if matches.next().is_some() {
            return Err(CompileError::InstanceAmbiguous(format!("{} ({})", cls, typ)));
        }
        for ClassQuant(cls, var) in inst.quants.iter() {
            let typ = map.get(var).unwrap();
            if let BaseType::Var(var) = typ.base && typ.args.len() == 0 {
                quants.push(ClassQuant(cls.clone(), var));
            } else {
                self.resolve_inst(cls, typ, quants)?;
            }
        }
        Ok(())
    }

    fn load_expr(&mut self, expr: &ast::Expr) -> Result<TExpr, CompileError> {
        let expr = match expr {
            ast::Expr::Var(ident) => {
                if let Some(var) = self.lclstack_get(ident) {
                    Ok(Expr::Lcl(var))
                } else if self.functypes.contains_key(&ident.name) {
                    Ok(Expr::Fun(ident.name.clone()))
                } else {
                    Err(CompileError::LocalNotFound(ident.loc, ident.name.clone()))
                }
            }
            ast::Expr::Let(pat, bind, body) => {
                let bind = self.load_expr(bind)?.into();
                let mut num = 0;
                let pat = self.load_pat(pat, &mut num, true)?;
                let body = self.load_expr(body)?.into();
                self.lclstack_pop(num);
                Ok(Expr::Let(pat, bind, body))
            }
            ast::Expr::Match(scrut, alts) => {
                let scrut = self.load_expr(scrut)?.into();
                let mut newalts = Vec::new();
                for (pat, alt) in alts.iter() {
                    let mut num = 0;
                    let newpat = self.load_pat(pat, &mut num, false)?;
                    if let Pat::Lcl(..) = &newpat {
                        return Err(CompileError::PatNotCtr(pat.loc));
                    }
                    let alt = self.load_expr(alt)?;
                    self.lclstack_pop(num);
                    newalts.push((newpat, alt));
                }
                Ok(Expr::Match(scrut, newalts))
            }
            ast::Expr::Lam(args, body) => {
                let mut patargs = Vec::new();
                let mut num = 0;
                for pat in args.iter() {
                    patargs.push(self.load_pat(pat, &mut num, true)?);
                }
                let mut body = self.load_expr(body)?.into();
                self.lclstack_pop(num);

                let mut args = Vec::new();
                for pat in patargs.into_iter().rev() {
                    if let Pat::Lcl(var, _) = pat {
                        args.push(var);
                    } else {
                        let var = self.next_lclvar();
                        args.push(var);
                        body = Expr::Let(pat, Expr::Lcl(var).into(), body).into();
                    }
                }
                args.reverse();
                Ok(Expr::Lam(args, body))
            }
            ast::Expr::If(cond, then, els) => {
                let cond = self.load_expr(cond)?.into();
                let then = self.load_expr(then)?.into();
                let els = self.load_expr(els)?.into();
                Ok(Expr::If(cond, then, els))
            }
            ast::Expr::App(fun, arg) => {
                let fun = self.load_expr(fun)?.into();
                let arg = self.load_expr(arg)?.into();
                Ok(Expr::App(fun, arg))
            }
            ast::Expr::Tpl(fields) => {
                let mut newfields = Vec::new();
                for field in fields.iter() {
                    let field = self.load_expr(field)?;
                    newfields.push(field);
                }
                Ok(Expr::Tpl(newfields))
            }
            ast::Expr::I32(i) => Ok(Expr::I32(*i)),
            ast::Expr::I64(i) => Ok(Expr::I64(*i)),
            ast::Expr::F32(f) => Ok(Expr::F32(*f)),
            ast::Expr::F64(f) => Ok(Expr::F64(*f)),
            ast::Expr::Char(c) => Ok(Expr::Char(*c)),
            ast::Expr::Unit => Ok(Expr::Unit),
            ast::Expr::Nil => Ok(Expr::Nil),
            ast::Expr::True => Ok(Expr::True),
            ast::Expr::False => Ok(Expr::False),
            ast::Expr::World => Ok(Expr::World),
            ast::Expr::Error => Ok(Expr::Error),
            ast::Expr::Blt(blt) => Ok(Expr::Blt(blt.clone())),
            ast::Expr::Ops(..) => unreachable!(),
        }?;

        Ok(expr.into())
    }

    fn load_pat(&mut self, pat: &ast::Pat, num: &mut usize, irrefut: bool) -> Result<Pat, CompileError> {
        match &pat.typ {
            ast::Patt::Var(ident) => {
                if ident.name == "_" {
                    Ok(Pat::Lcl(self.next_lclvar(), None))
                } else if let Some((_, fields, _, refut)) = self.ctrsmap.get(&ident.name) {
                    if fields.len() != 0 {
                        return Err(CompileError::PatArity(pat.loc, fields.len()));
                    }
                    if irrefut && *refut {
                        return Err(CompileError::PatRefut(pat.loc));
                    }
                    Ok(Pat::Ctr(ident.name.clone(), vec![]))
                } else {
                    *num += 1;
                    Ok(Pat::Lcl(self.lclstack_push(ident), None))
                }
            }
            ast::Patt::Ctr(ctr, idents) => {
                if let Some((_, fields, _, refut)) = self.ctrsmap.get(&ctr.name) {
                    if fields.len() != idents.len() {
                        return Err(CompileError::PatArity(pat.loc, fields.len()));
                    }
                    if irrefut && *refut {
                        return Err(CompileError::PatRefut(pat.loc));
                    }
                } else {
                    return Err(CompileError::CtrNotFound(ctr.loc, ctr.name.clone()));
                }
                let mut lcls = Vec::new();
                for ident in idents.iter() {
                    if ident.name == "_" {
                        lcls.push((self.next_lclvar(), None));
                    } else {
                        *num += 1;
                        lcls.push((self.lclstack_push(ident), None));
                    }
                }
                Ok(Pat::Ctr(ctr.name.clone(), lcls))
            }
            ast::Patt::Cons(x, xs) => {
                if irrefut {
                    return Err(CompileError::PatRefut(pat.loc));
                }
                let x = if x.name == "_" {
                    self.next_lclvar()
                } else {
                    *num += 1;
                    self.lclstack_push(x)
                };
                let xs = if xs.name == "_" {
                    self.next_lclvar()
                } else {
                    *num += 1;
                    self.lclstack_push(xs)
                };
                Ok(Pat::Cons(x, None, xs, None))
            }
            ast::Patt::Nil => {
                if irrefut {
                    return Err(CompileError::PatRefut(pat.loc));
                }
                Ok(Pat::Nil)
            }
            ast::Patt::Tpl(idents) => {
                let mut lcls = Vec::new();
                for ident in idents.iter() {
                    if ident.name == "_" {
                        lcls.push((self.next_lclvar(), None));
                    } else {
                        *num += 1;
                        lcls.push((self.lclstack_push(ident), None));
                    }
                }
                Ok(Pat::Tpl(lcls))
            }
        }
    }

    fn infer_kind(&mut self, constraints: &mut VecDeque<(Kind, Kind)>, typ: &ast::Type, strict: bool, genr: bool) -> Result<Kind, CompileError> {
        let ast::Type(base, args, _) = typ;
        let kleft = self.kindof(base, strict, genr)?;
        let kres = Kind::Var(self.next_kindvar());
        let mut kapp = kres.clone();
        for arg in args.iter().rev() {
            let karg = self.infer_kind(constraints, arg, strict, genr)?;
            kapp = Kind::Arrow(karg.into(), kapp.into());
        }
        constraints.push_back((kleft, kapp));
        Ok(kres)
    }

    fn kindof(&mut self, base: &ast::BaseType, strict: bool, genr: bool) -> Result<Kind, CompileError> {
        match base {
            ast::BaseType::Var(ident) => {
                if let Some(decl) = self.types.get(&ident.name) {
                    let mut kind = decl.kind.clone();
                    kind.genr(self);
                    Ok(kind)
                } else if let Some(alias) = self.aliases.get(&ident.name) {
                    let mut kind = alias.kind.clone();
                    kind.genr(self);
                    Ok(kind)
                } else  {
                    if strict {
                        let (_, kind) = self.varmap_get(&ident)?;
                        Ok(kind)
                    } else {
                        let (_, kind) = self.varmap_put(&ident, genr);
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
            ast::BaseType::I32 => {
                Ok(Kind::Star)
            }
            ast::BaseType::I64 => {
                Ok(Kind::Star)
            }
            ast::BaseType::F32 => {
                Ok(Kind::Star)
            }
            ast::BaseType::F64 => {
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
        }
    }

    fn infer_type(&mut self, texpr: &mut TExpr, constraints: &mut VecDeque<(Type, Type)>, quants: &mut Vec<ClassQuant>, curr: &str) -> Result<Type, CompileError> {
        let typ = match &mut texpr.expr {
            Expr::Fun(name) => {
                if let Some(polytyp) = self.functypes.get(name).unwrap().clone() {
                    let PolyType { quants: mut pquants, typ: mut ptyp } = polytyp;
                    if name == curr {
                        Ok(ptyp)
                    } else {
                        let mut free = Vec::new();
                        ptyp.free(&mut free);
                        for var in free.into_iter() {
                            let newvar = self.next_typevar();
                            let new = Type { base: BaseType::Var(newvar), args: vec![] };
                            ptyp.subst(var, &new);
                            for ClassQuant(_, quant) in pquants.iter_mut() {
                                if *quant == var {
                                    *quant = newvar;
                                }
                            }
                        }
                        quants.append(&mut pquants);
                        Ok(ptyp)
                    }
                } else {
                    Err(CompileError::TypeNotKnown(name.clone()))
                }
            }
            Expr::Lcl(var) => {
                Ok(self.lclmap_get(var))
            }
            Expr::App(fun, arg) => {
                let tfun = self.infer_type(fun, constraints, quants, curr)?;
                let targ = self.infer_type(arg, constraints, quants, curr)?;
                let tres = self.next_type();
                constraints.push_back((tfun, Type { base: BaseType::Func, args: vec![targ, tres.clone()] }));
                Ok(tres)
            }
            Expr::Let(pat, bind, body) => {
                let tbind = self.infer_type(bind, constraints, quants, curr)?;
                let tpat = self.infer_pat(pat);
                constraints.push_back((tpat, tbind));
                let tbody = self.infer_type(body, constraints, quants, curr)?;
                Ok(tbody)
            }
            Expr::Match(scrut, alts) => {
                let tscrut = self.infer_type(scrut, constraints, quants, curr)?;
                let mut talts = Vec::new();
                for (pat, alt) in alts.iter_mut() {
                    let tpat = self.infer_pat(pat);
                    constraints.push_back((tscrut.clone(), tpat));
                    let talt = self.infer_type(alt, constraints, quants, curr)?;
                    talts.push(talt);
                }
                let mut talts = talts.into_iter();
                let tout = talts.next().unwrap();
                for talt in talts {
                    constraints.push_back((tout.clone(), talt));
                }
                Ok(tout)
            }
            Expr::Lam(args, body) => {
                let mut targs = Vec::new();
                for arg in args.iter() {
                    let targ = self.next_type();
                    self.lclmap_add(*arg, targ.clone());
                    targs.push(targ);
                }
                let mut tfun = self.infer_type(body, constraints, quants, curr)?;
                for targ in targs.into_iter().rev() {
                    tfun = Type { base: BaseType::Func, args: vec![targ, tfun] };
                }
                Ok(tfun)
            }
            Expr::If(cond, then, els) => {
                let tcond = self.infer_type(cond, constraints, quants, curr)?;
                let tthen = self.infer_type(then, constraints, quants, curr)?;
                let tels = self.infer_type(els, constraints, quants, curr)?;
                constraints.push_back((tcond, Type { base: BaseType::Bool, args: vec![] }));
                constraints.push_back((tthen.clone(), tels));
                Ok(tthen)
            }
            Expr::Tpl(fields) => {
                let mut tfields = Vec::new();
                for field in fields.iter_mut() {
                    let tfield = self.infer_type(field, constraints, quants, curr)?;
                    tfields.push(tfield);
                }
                let ttpl = Type { base: BaseType::Tuple(fields.len()), args: tfields };
                Ok(ttpl)
            }
            Expr::I32(_) => Ok(Type { base: BaseType::I32, args: vec![] }),
            Expr::I64(_) => Ok(Type { base: BaseType::I64, args: vec![] }),
            Expr::F32(_) => Ok(Type { base: BaseType::F32, args: vec![] }),
            Expr::F64(_) => Ok(Type { base: BaseType::F64, args: vec![] }),
            Expr::Char(_) => Ok(Type { base: BaseType::Char, args: vec![] }),
            Expr::Unit => Ok(Type { base: BaseType::Unit, args: vec![] }),
            Expr::Nil => Ok(Type { base: BaseType::List, args: vec![self.next_type()] }),
            Expr::True => Ok(Type { base: BaseType::Bool, args: vec![] }),
            Expr::False => Ok(Type { base: BaseType::Bool, args: vec![] }),
            Expr::World => Ok(Type { base: BaseType::World, args: vec![] }),
            Expr::Error => Ok(self.next_type()),
            Expr::Blt(_) => Ok(self.next_type()),
            Expr::Pack(..) => unreachable!(),
        }?;

        texpr.typ = Some(typ.clone());
        Ok(typ)
    }

    fn infer_pat(&mut self, pat: &mut Pat) -> Type {
        match pat {
            Pat::Lcl(lcl, tlcl) => {
                let typ = self.next_type();
                *tlcl = Some(typ.clone());
                self.lclmap_add(*lcl, typ.clone());
                typ
            }
            Pat::Ctr(name, lcls) => {
                let (mut tout, mut tfields, _, _) = self.ctrsmap.get(name).unwrap().clone();
                let mut free = Vec::new();
                tout.free(&mut free);
                for var in free.into_iter() {
                    let new = self.next_type();
                    tout.subst(var, &new);
                    for tfield in tfields.iter_mut() {
                        tfield.subst(var, &new);
                    }
                }
                for ((lcl, tlcl), tfield) in zip(lcls.iter_mut(), tfields.into_iter()) {
                    *tlcl = Some(tfield.clone());
                    self.lclmap_add(*lcl, tfield);
                }
                tout
            }
            Pat::Tpl(lcls) => {
                let mut typs = Vec::new();
                for (lcl, tlcl) in lcls.iter_mut() {
                    let typ = self.next_type();
                    *tlcl = Some(typ.clone());
                    self.lclmap_add(*lcl, typ.clone());
                    typs.push(typ);
                }
                Type { base: BaseType::Tuple(lcls.len()), args: typs }
            }
            Pat::Cons(x, typx, xs, typxs) => {
                let tx = self.next_type();
                *typx = Some(tx.clone());
                self.lclmap_add(*x, tx.clone());
                let txs = Type { base: BaseType::List, args: vec![tx] };
                *typxs = Some(txs.clone());
                self.lclmap_add(*xs, txs.clone());
                txs
            }
            Pat::Nil => {
                let typ = self.next_type();
                Type { base: BaseType::List, args: vec![typ] }
            }
        }
    }

    fn load_type(&mut self, typ: &ast::Type, strict: bool) -> Result<Type, CompileError> {
        let ast::Type(astbase, astargs, _) = typ;

        let mut aliasloc = None;
        let mut base = match astbase {
            ast::BaseType::Var(ident) => {
                if self.types.contains_key(&ident.name) {
                    BaseType::Decl(ident.name.clone())
                } else if self.aliases.contains_key(&ident.name) {
                    aliasloc = Some(ident.loc);
                    BaseType::Decl(ident.name.clone())
                } else {
                    if strict {
                        let (var, _) = self.varmap_get(ident)?;
                        BaseType::Var(var)
                    } else {
                        let (var, _) = self.varmap_put(ident, false);
                        BaseType::Var(var)
                    }
                }
            }
            ast::BaseType::Fun => BaseType::Func,
            ast::BaseType::Tuple(n) => BaseType::Tuple(*n),
            ast::BaseType::List => BaseType::List,
            ast::BaseType::I32 => BaseType::I32,
            ast::BaseType::I64 => BaseType::I64,
            ast::BaseType::F32 => BaseType::F32,
            ast::BaseType::F64 => BaseType::F64,
            ast::BaseType::Char => BaseType::Char,
            ast::BaseType::Bool => BaseType::Bool,
            ast::BaseType::Unit => BaseType::Unit,
            ast::BaseType::World => BaseType::World,
            ast::BaseType::File => BaseType::File,
        };

        let mut args = Vec::new();
        for arg in astargs.iter() {
            args.push(self.load_type(arg, strict)?);
        }

        if let BaseType::Decl(name) = &base {
            if let Some(TypeAlias { args: vars, body, .. }) = self.aliases.get(name) {
                if args.len() < vars.len() {
                    return Err(CompileError::AliasArity(aliasloc.unwrap(), name.clone()));
                }
                let mut rest = args.split_off(vars.len());
                let mut body = body.clone();
                for (var, new) in zip(vars.iter(), args.into_iter()) {
                    body.subst(*var, &new);
                }
                Type { base, args } = body;
                args.append(&mut rest);
            }
        }

        Ok(Type { base, args })
    }

    fn transform_lets(&mut self) {
        for (_, func) in self.funcs.iter_mut() {
            func.body.transform_lets();
        }
    }

    fn template(&mut self) -> Result<VecMap<String, (Func, Type)>, CompileError> {
        let templater = Templater::new(&self.funcs, &self.functypes)?;
        let newfuncs = templater.template();

        Ok(newfuncs)
    }

    fn emit_program(&self, newfuncs: VecMap<String, (Func, Type)>) -> hir::Program {
        let mut funcs = Vec::new();
        let mut cafs = Vec::new();

        let lang_start = hir::Func {
            name: "_lang_start".into(),
            args: vec![],
            tret: hir::Type::World,
            body: hir::TExpr {
                typ: hir::Type::World,
                expr: hir::Expr::App(
                    hir::TExpr {
                        typ: hir::Type::Func(vec![hir::Type::World], hir::Type::World.into()),
                        expr: hir::Expr::Caf("main".into()),
                    }.into(),
                    vec![hir::TExpr {
                        typ: hir::Type::World,
                        expr: hir::Expr::World,
                    }],
                ),
            },
        };
        funcs.push(lang_start);

        for (name, (func, typ)) in newfuncs.iter() {
            let body = self.emit_expr(&func.body, &newfuncs);
            let typ = self.emit_type(typ, func.args.len());
            let name = name.clone();

            if func.args.len() == 0 {
                let caf = hir::Caf { name, typ, body };
                cafs.push(caf);
            } else {
                if let hir::Type::Func(targs, tret) = typ {
                    let mut args = Vec::new();
                    for (LclVar(lcl), targ) in zip(func.args.iter(), targs.into_iter()) {
                        let bind = hir::Bind {
                            lcl: *lcl,
                            usage: hir::Usage::Lazy,
                            typ: targ,
                        };
                        args.push(bind);
                    }
                    let tret = *tret;
                    let func = hir::Func { name, args, tret, body };
                    funcs.push(func);
                } else {
                    unreachable!();
                }
            }
        }

        hir::Program { funcs, cafs }
    }

    fn emit_expr(&self, texpr: &TExpr, newfuncs: &VecMap<String, (Func, Type)>) -> hir::TExpr {
        let typ = self.emit_type(texpr.typ.as_ref().unwrap(), 0);
        let expr = match &texpr.expr {
            Expr::Fun(name) => {
                let (func, _) = newfuncs.get(name).unwrap();
                let name = name.clone();
                if func.args.len() == 0 {
                    hir::Expr::Caf(name)
                } else {
                    hir::Expr::Func(name)
                }
            }
            Expr::App(fun, arg) => {
                // TODO split based on arity
                let mut fun = &*fun;
                let arg = self.emit_expr(arg, newfuncs);
                let mut args = vec![arg];
                while let Expr::App(inner, arg) = &fun.expr {
                    let arg = self.emit_expr(arg, newfuncs);
                    args.push(arg);
                    fun = inner;
                }
                args.reverse();
                let fun = self.emit_expr(fun, newfuncs).into();
                hir::Expr::App(fun, args)
            }
            Expr::Let(pat, expr, body) => {
                if let Pat::Lcl(LclVar(lcl), tlcl) = pat {
                    let typ = self.emit_type(tlcl.as_ref().unwrap(), 0);
                    let bind = hir::Bind {
                        lcl: *lcl,
                        typ,
                        usage: hir::Usage::Lazy,
                    };
                    let expr = self.emit_expr(expr, newfuncs).into();
                    let body = self.emit_expr(body, newfuncs).into();
                    hir::Expr::Let(bind, expr, body)
                } else {
                    unreachable!()
                }
            }
            Expr::Match(scrut, alts) => {
                let scrut = self.emit_expr(scrut, newfuncs).into();
                let mut newalts = Vec::new();
                for (pat, expr) in alts.iter() {
                    let (tag, binds) = self.emit_alt(pat);
                    let expr = self.emit_expr(expr, newfuncs);
                    newalts.push((tag, binds, expr));
                }
                hir::Expr::Match(scrut, newalts)
            }
            Expr::If(cond, then, els) => {
                let cond = self.emit_expr(cond, newfuncs).into();
                let then = self.emit_expr(then, newfuncs).into();
                let els = self.emit_expr(els, newfuncs).into();
                hir::Expr::If(cond, then, els)
            }
            Expr::Tpl(fields) => {
                let mut args = Vec::new();
                let mut targs = Vec::new();
                for field in fields.iter() {
                    let arg = self.emit_expr(field, newfuncs);
                    targs.push(arg.typ.clone());
                    args.push(arg);
                }
                let tpack = hir::Type::Func(targs, hir::Type::Pack.into());
                let pack = hir::TExpr { typ: tpack, expr: hir::Expr::Pack(0, fields.len()) };
                hir::Expr::App(pack.into(), args)
            }
            Expr::Pack(tag, arity) => hir::Expr::Pack(*tag, *arity),
            Expr::Nil => hir::Expr::Pack(0, 0),
            Expr::Lcl(LclVar(lcl)) => hir::Expr::Loc(*lcl),
            Expr::Blt(name) => hir::Expr::Blt(name.clone()),
            Expr::I32(n) => hir::Expr::I32(*n),
            Expr::I64(n) => hir::Expr::I64(*n),
            Expr::F32(f) => hir::Expr::F32(*f),
            Expr::F64(f) => hir::Expr::F64(*f),
            Expr::Char(c) => hir::Expr::Char(*c),
            Expr::True => hir::Expr::True,
            Expr::False => hir::Expr::False,
            Expr::Unit => hir::Expr::Unit,
            Expr::World => hir::Expr::World,
            Expr::Error => hir::Expr::Error,
            Expr::Lam(..) => todo!(),
        };
        hir::TExpr { typ, expr }
    }

    fn emit_alt(&self, pat: &Pat) -> (u32, Vec<hir::Bind>) {
        match pat {
            Pat::Lcl(..) => unreachable!(),
            Pat::Ctr(name, lcls) => {
                let (_, _, tag, _) = self.ctrsmap.get(name).unwrap();
                let mut binds = Vec::new();
                for (LclVar(lcl), typ) in lcls.iter() {
                    let typ = self.emit_type(typ.as_ref().unwrap(), 0);
                    let bind = hir::Bind {
                        lcl: *lcl,
                        typ,
                        usage: hir::Usage::Lazy,
                    };
                    binds.push(bind);
                }
                (*tag as u32, binds)
            }
            Pat::Tpl(lcls) => {
                let mut binds = Vec::new();
                for (LclVar(lcl), typ) in lcls.iter() {
                    let typ = self.emit_type(typ.as_ref().unwrap(), 0);
                    let bind = hir::Bind {
                        lcl: *lcl,
                        typ,
                        usage: hir::Usage::Lazy,
                    };
                    binds.push(bind);
                }
                (0, binds)
            }
            Pat::Cons(LclVar(x), xtyp, LclVar(xs), xstyp) => {
                let xtyp = self.emit_type(xtyp.as_ref().unwrap(), 0);
                let xbind = hir::Bind {
                    lcl: *x,
                    typ: xtyp,
                    usage: hir::Usage::Lazy,
                };
                let xstyp = self.emit_type(xstyp.as_ref().unwrap(), 0);
                let xsbind = hir::Bind {
                    lcl: *xs,
                    typ: xstyp,
                    usage: hir::Usage::Lazy,
                };
                (1, vec![xbind, xsbind])
            }
            Pat::Nil => {
                (0, vec![])
            }
        }
    }

    fn emit_type(&self, mut typ: &Type, len: usize) -> hir::Type {
        if len > 0 {
            let mut targs = Vec::new();
            for _ in 0..len {
                if let BaseType::Func = &typ.base {
                    let targ = self.emit_type(&typ.args[0], 0);
                    targs.push(targ);
                    typ = &typ.args[1];
                } else {
                    unreachable!();
                }
            }
            let tret = self.emit_type(typ, 0);
            hir::Type::Func(targs, tret.into())
        } else {
            match &typ.base {
                BaseType::I32 => hir::Type::I32,
                BaseType::I64 => hir::Type::I64,
                BaseType::F32 => hir::Type::F32,
                BaseType::F64 => hir::Type::F64,
                BaseType::Bool => hir::Type::Bool,
                BaseType::Char => hir::Type::Char,
                BaseType::Unit => hir::Type::Unit,
                BaseType::World => hir::Type::World,
                BaseType::Decl(_) => hir::Type::Pack,
                BaseType::Tuple(_) => hir::Type::Pack,
                BaseType::List => hir::Type::Pack,
                BaseType::File => todo!(), // TODO if we have file support
                BaseType::Var(_) => hir::Type::Any,
                BaseType::Func => {
                    let targ = self.emit_type(&typ.args[0], 0);
                    let mut targs = vec![targ];
                    typ = &typ.args[1];
                    while let BaseType::Func = &typ.base {
                        let targ = self.emit_type(&typ.args[0], 0);
                        targs.push(targ);
                        typ = &typ.args[1];
                    }
                    let tret = self.emit_type(typ, 0);
                    hir::Type::Func(targs, tret.into())
                }
            }
        }
    }

    fn varmap_add(&mut self, ident: &ast::Ident) -> Result<(TypeVar, Kind), CompileError> {
        let var = self.next_typevar();
        let kind = Kind::Var(self.next_kindvar());
        if self.varmap.insert(ident.name.clone(), (var, kind.clone(), true)).is_some() {
            Err(CompileError::VarExists(ident.loc, ident.name.clone()))
        } else {
            Ok((var, kind))
        }
    }

    fn varmap_put(&mut self, ident: &ast::Ident, genr: bool) -> (TypeVar, Kind) {
        if let Some((var, kind, _)) = self.varmap.get(&ident.name) {
            (*var, kind.clone())
        } else {
            let var = self.next_typevar();
            let kind = if genr {
                Kind::Var(self.next_kindvar())
            } else {
                Kind::Star
            };
            self.varmap.insert(ident.name.clone(), (var, kind.clone(), false));
            (var, kind)
        }
    }

    fn varmap_get(&self, ident: &ast::Ident) -> Result<(TypeVar, Kind), CompileError> {
        if let Some((var, kind, _)) = self.varmap.get(&ident.name) {
            Ok((*var, kind.clone()))
        } else {
            Err(CompileError::VarNotFound(ident.loc, ident.name.clone()))
        }
    }

    fn varmap_halfclear(&mut self) {
        self.varmap.retain(|_, (_, _, keep)| *keep);
    }

    fn lclstack_push(&mut self, ident: &ast::Ident) -> LclVar {
        let var = self.next_lclvar();
        self.lclstack.push((ident.name.clone(), var));
        var
    }

    fn lclstack_get(&mut self, ident: &ast::Ident) -> Option<LclVar> {
        if let Some((_, var)) = self.lclstack.iter().rev().find(|(name, _)| name == &ident.name) {
            Some(*var)
        } else {
            None
        }
    }

    fn lclstack_pop(&mut self, num: usize) {
        for _ in 0..num {
            self.lclstack.pop();
        }
    }

    fn lclmap_add(&mut self, lcl: LclVar, typ: Type) {
        self.lclmap.insert(lcl, typ);
    }

    fn lclmap_get(&mut self, lcl: &LclVar) -> Type {
        self.lclmap.get(lcl).unwrap().clone()
    }

    fn next_typevar(&mut self) -> TypeVar {
        self.currtype += 1;
        TypeVar(self.currtype)
    }

    fn next_type(&mut self) -> Type {
        Type { base: BaseType::Var(self.next_typevar()), args: vec![] }
    }

    fn next_kindvar(&mut self) -> KindVar {
        self.currkind += 1;
        KindVar(self.currkind)
    }

    fn next_lclvar(&mut self) -> LclVar {
        self.currlcl += 1;
        LclVar(self.currlcl)
    }
}

struct KindSolver<'k> {
    constraints: VecDeque<(Kind, Kind)>,
    target: Option<&'k mut Kind>,
}

impl<'k> KindSolver<'k> {
    fn new(constraints: VecDeque<(Kind, Kind)>, target: Option<&'k mut Kind>) -> Self {
        KindSolver {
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
        if kind.occurs(var) {
            return Err(CompileError::Kind(format!("recursive kind ({} = {})", var, kind)));
        }
        for (k1, k2) in self.constraints.iter_mut() {
            k1.subst(var, &kind);
            k2.subst(var, &kind);
        }
        if let Some(ref mut target) = self.target {
            target.subst(var, &kind);
        }
        Ok(())
    }
}

struct TypeSolver<'t> {
    constraints: VecDeque<(Type, Type)>,
    quants: &'t mut Vec<ClassQuant>,
    insts: &'t mut Vec<(String, Type)>,
    target: &'t mut Type,
    texpr: Option<&'t mut TExpr>,
}

impl<'t> TypeSolver<'t> {
    fn new(
        constraints: VecDeque<(Type, Type)>,
        quants: &'t mut Vec<ClassQuant>,
        insts: &'t mut Vec<(String, Type)>,
        target: &'t mut Type,
        texpr: Option<&'t mut TExpr>,
    ) -> Self {
        TypeSolver {
            constraints,
            quants,
            insts,
            target,
            texpr,
        }
    }

    fn digest(mut self) -> Result<(), CompileError> {
        while let Some((k1, k2)) = self.constraints.pop_front() {
            self.constr(k1, k2)?;
        }
        dedup_quants(&mut self.quants);
        Ok(())
    }

    fn constr(&mut self, mut t1: Type, mut t2: Type) -> Result<(), CompileError> {
        if t1 == t2 {
            return Ok(());
        }
        match (&t1.base, &t2.base) {
            (BaseType::Var(var), _) if t1.args.len() == 0 => self.bind(*var, t2),
            (_, BaseType::Var(var)) if t2.args.len() == 0 => self.bind(*var, t1),
            (BaseType::Var(var), _) if t1.args.len() <= t2.args.len() => {
                let rest = t2.args.split_off(t2.args.len() - t1.args.len());
                self.bind(*var, t2)?;
                for (p1, p2) in zip(t1.args.into_iter(), rest.into_iter()).rev() {
                    self.constraints.push_front((p1, p2));
                }
                Ok(())
            }
            (_, BaseType::Var(var)) if t2.args.len() <= t1.args.len() => {
                let rest = t1.args.split_off(t1.args.len() - t2.args.len());
                self.bind(*var, t1)?;
                for (p1, p2) in zip(rest.into_iter(), t2.args.into_iter()).rev() {
                    self.constraints.push_front((p1, p2));
                }
                Ok(())
            }
            _ => {
                if t1.base == t2.base && t1.args.len() == t2.args.len() {
                    for (p1, p2) in zip(t1.args.into_iter(), t2.args.into_iter()).rev() {
                        self.constraints.push_front((p1, p2));
                    }
                    Ok(())
                } else {
                    Err(CompileError::Type(format!("types don't match: {} & {}", t1, t2)))
                }
            }
        }
    }

    fn bind(&mut self, var: TypeVar, typ: Type) -> Result<(), CompileError> {
        if typ.occurs(var) {
            return Err(CompileError::Type(format!("recursive type ({} = {})", var, typ)));
        }
        for (t1, t2) in self.constraints.iter_mut() {
            t1.subst(var, &typ);
            t2.subst(var, &typ);
        }
        for (_, insttyp) in self.insts.iter_mut() {
            insttyp.subst(var, &typ);
        }
        if let BaseType::Var(new) = typ.base && typ.args.len() == 0 {
            for ClassQuant(_, old) in self.quants.iter_mut() {
                if *old == var {
                    *old = new;
                }
            }
        } else {
            self.quants.retain(|ClassQuant(cls, old)| {
                if *old == var {
                    self.insts.push((cls.clone(), typ.clone()));
                    false
                } else {
                    true
                }
            });
        }
        self.target.subst(var, &typ);
        if let Some(texpr) = &mut self.texpr {
            texpr.subst_type(var, &typ);
        }
        Ok(())
    }
}

fn dedup_quants(quants: &mut Vec<ClassQuant>) {
    let mut set = HashSet::new();
    quants.retain(|quant| {
        set.insert(quant.clone())
    });
}

impl Kind {
    fn free(&self, free: &mut Vec<KindVar>) {
        match self {
            Kind::Var(var) => {
                if !free.contains(var) {
                    free.push(*var);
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

    fn subst(&mut self, var: KindVar, new: &Kind) {
        match self {
            Kind::Var(old) => {
                if *old == var {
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

    fn genr(&mut self, ctx: &mut Context) {
        let mut free = Vec::new();
        self.free(&mut free);
        for var in free.into_iter() {
            let new = Kind::Var(ctx.next_kindvar());
            self.subst(var, &new);
        }
    }
}

impl Type {
    fn free(&self, free: &mut Vec<TypeVar>) {
        if let BaseType::Var(var) = &self.base {
            if !free.contains(var) {
                free.push(*var);
            }
        }
        for arg in self.args.iter() {
            arg.free(free);
        }
    }

    fn occurs(&self, var: TypeVar) -> bool {
        let mut free = Vec::new();
        self.free(&mut free);
        free.contains(&var)
    }

    fn subst(&mut self, var: TypeVar, new: &Type) {
        for arg in self.args.iter_mut() {
            arg.subst(var, new);
        }
        match &self.base {
            BaseType::Var(old) => {
                if *old == var {
                    let mut rest = std::mem::take(&mut self.args);
                    *self = new.clone();
                    self.args.append(&mut rest);
                }
            }
            _ => ()
        }
    }

    fn subtype(&self, supr: &Type, map: &mut HashMap<TypeVar, Type>) -> bool {
        if self == supr {
            return true;
        }
        match (&self.base, &supr.base) {
            (_, BaseType::Var(var)) if supr.args.len() == 0 => {
                Type::bind(*var, self, map)
            }
            (BaseType::Var(_), _) if self.args.len() == 0 => {
                false
            }
            (_, BaseType::Var(var)) if supr.args.len() <= self.args.len() => {
                let mut subt = self.clone();
                let rest = subt.args.split_off(subt.args.len() - supr.args.len());
                Type::bind(*var, &subt, map) && zip(rest.iter(), supr.args.iter()).all(|(p1, p2)| p1.subtype(p2, map))
            }
            (BaseType::Var(_), _) => {
                false
            }
            _ => {
                if self.base == supr.base && self.args.len() == supr.args.len() {
                    zip(self.args.iter(), supr.args.iter()).all(|(p1, p2)| p1.subtype(p2, map))
                } else {
                    false
                }
            }
        }
    }

    fn bind(var: TypeVar, typ: &Type, map: &mut HashMap<TypeVar, Type>) -> bool {
        if let Some(other) = map.get(&var) {
            typ == other
        } else {
            map.insert(var, typ.clone());
            true
        }
    }

    fn is_generic(&self) -> bool {
        if let BaseType::Var(_) = &self.base {
            true
        } else {
            for t in self.args.iter() {
                if t.is_generic() {
                    return true;
                }
            }
            false
        }
    }
}

impl Into<TExpr> for Expr {
    fn into(self) -> TExpr {
        TExpr { expr: self, typ: None }
    }
}

impl Into<Box<TExpr>> for Expr {
    fn into(self) -> Box<TExpr> {
        Box::new(TExpr { expr: self, typ: None })
    }
}

impl TExpr {
    fn transform_lets(&mut self) {
        if let Expr::Let(pat, _, _) = &mut self.expr {
            match pat {
                Pat::Lcl(..) => (),
                _ => {
                    if let Expr::Let(pat, bind, body) = std::mem::replace(&mut self.expr, Expr::Error) {
                        self.expr = Expr::Match(bind, vec![(pat, *body)]);
                    } else {
                        unreachable!();
                    }
                }
            }
        }
    }

    fn subst_type(&mut self, var: TypeVar, new: &Type) {
        if let Some(typ) = &mut self.typ {
            typ.subst(var, new);
        }
        match &mut self.expr {
            Expr::App(fun, arg) => {
                fun.subst_type(var, new);
                arg.subst_type(var, new);
            }
            Expr::Let(pat, bind, body) => {
                pat.subst_type(var, new);
                bind.subst_type(var, new);
                body.subst_type(var, new);
            }
            Expr::Match(scrut, alts) => {
                scrut.subst_type(var, new);
                for (pat, alt) in alts.iter_mut() {
                    pat.subst_type(var, new);
                    alt.subst_type(var, new);
                }
            }
            Expr::If(cond, then, els) => {
                cond.subst_type(var, new);
                then.subst_type(var, new);
                els.subst_type(var, new);
            }
            Expr::Lam(_, body) => {
                body.subst_type(var, new);
            }
            Expr::Tpl(fields) => {
                for field in fields.iter_mut() {
                    field.subst_type(var, new);
                }
            }
            _ => (),
        }
    }
}

impl Pat {
    fn subst_type(&mut self, var: TypeVar, new: &Type) {
        match self {
            Pat::Lcl(_, typ) => {
                if let Some(typ) = typ {
                    typ.subst(var, new);
                }
            }
            Pat::Ctr(_, fields) => {
                for (_, typ) in fields.iter_mut() {
                    if let Some(typ) = typ {
                        typ.subst(var, new);
                    }
                }
            }
            Pat::Tpl(fields) => {
                for (_, typ) in fields.iter_mut() {
                    if let Some(typ) = typ {
                        typ.subst(var, new);
                    }
                }
            }
            Pat::Cons(_, xtyp, _, xstyp) => {
                if let Some(xtyp) = xtyp {
                    xtyp.subst(var, new);
                }
                if let Some(xstyp) = xstyp {
                    xstyp.subst(var, new);
                }
            }
            Pat::Nil => (),
        }
    }
}

struct Templater<'t> {
    funcs: &'t VecMap<String, Func>,
    types: HashMap<String, Type>,
    newfuncs: VecMap<String, (Func, Type)>,
    queue: VecDeque<(String, Func, Type)>,
    emitted: HashMap<String, HashMap<Type, String>>,
    renamemap: HashMap<String, String>,
    currtplt: usize,
    currfunc: usize,
}

impl<'t> Templater<'t> {
    fn new(funcs: &'t VecMap<String, Func>, functypes: &'t VecMap<String, Option<PolyType>>) -> Result<Templater<'t>, CompileError> {
        let main = funcs.get("main")
            .ok_or(CompileError::NoMain)?.clone();

        let mut types = HashMap::new();
        for (name, ptyp) in functypes.iter() {
            let ptyp = ptyp.as_ref().unwrap();
            types.insert(name.clone(), ptyp.typ.clone());
        }

        let tmain = types.get("main").unwrap().clone();

        Ok(Templater {
            funcs,
            types,
            newfuncs: VecMap::new(),
            queue: [("main".into(), main, tmain)].into(),
            emitted: HashMap::new(),
            renamemap: HashMap::new(),
            currtplt: 0,
            currfunc: 0,
        })
    }

    fn template(mut self) -> VecMap<String, (Func, Type)> {
        while let Some((name, func, typ)) = self.queue.pop_front() {
            self.template_func(name, func, typ);
        }

        let Templater { newfuncs, .. } = self;
        newfuncs
    }

    fn template_func(&mut self, name: String, mut func: Func, typ: Type) {
        if typ.is_generic() {
            panic!("{} :: {} is generic", name, typ);
        }
        self.template_expr(&mut func.body);
        self.newfuncs.insert(name, (func, typ));
    }

    fn template_expr(&mut self, expr: &mut TExpr) {
        match &mut expr.expr {
            Expr::Fun(name) => {
                let newname = if let Some(newname) = self.renamemap.get(name) {
                    newname.clone()
                } else {
                    if !name.chars().all(|c| c.is_ascii_alphanumeric() || c == '_') {
                        let newname = format!("_func{}", self.currfunc);
                        self.currfunc += 1;
                        self.renamemap.insert(name.clone(), newname.clone());
                        newname
                    } else {
                        name.clone()
                    }
                };

                if let Some(typemap) = self.emitted.get(&newname) {
                    if let Some(tname) = typemap.get(expr.typ.as_ref().unwrap()) {
                        *name = tname.clone();
                        return;
                    }
                }

                let mut tname = newname.clone();
                let ftyp = self.types.get(name).unwrap();
                if ftyp.is_generic() {
                    let mut ftyp = ftyp.clone();
                    let mut func = self.funcs.get(name).unwrap().clone();
                    tname = format!("_tplt{}_{}", self.currtplt, newname);
                    self.currtplt += 1;

                    let mut constraints = VecDeque::new();
                    let mut quants = Vec::new();
                    let mut insts = Vec::new();

                    constraints.push_back((ftyp.clone(), expr.typ.as_ref().unwrap().clone()));
                    TypeSolver::new(constraints, &mut quants, &mut insts, &mut ftyp, Some(&mut func.body)).digest()
                        .unwrap(); // TODO see if panics
                    if quants.len() != 0 || insts.len() != 0 {
                        panic!(); // TODO see if panics
                    }

                    self.queue.push_back((tname.clone(), func, ftyp));
                } else {
                    let func = self.funcs.get(name).unwrap().clone();
                    self.queue.push_back((newname.clone(), func, ftyp.clone()));
                }

                if let Some(typemap) = self.emitted.get_mut(&newname) {
                    typemap.insert(expr.typ.as_ref().unwrap().clone(), tname.clone());
                } else {
                    let mut typemap = HashMap::new();
                    typemap.insert(expr.typ.as_ref().unwrap().clone(), tname.clone());
                    self.emitted.insert(newname.clone(), typemap);
                }
                *name = tname;
            }
            Expr::App(fun, arg) => {
                self.template_expr(fun);
                self.template_expr(arg);
            }
            Expr::Let(_, bind, body) => {
                self.template_expr(bind);
                self.template_expr(body);
            }
            Expr::Match(scrut, alts) => {
                self.template_expr(scrut);
                for (_, expr) in alts.iter_mut() {
                    self.template_expr(expr);
                }
            }
            Expr::If(cond, then, els) => {
                self.template_expr(cond);
                self.template_expr(then);
                self.template_expr(els);
            }
            Expr::Lam(_, body) => {
                self.template_expr(body);
            }
            Expr::Tpl(fields) => {
                for expr in fields.iter_mut() {
                    self.template_expr(expr);
                }
            }
            _ => (),
        }
    }
}

impl std::fmt::Display for KindVar {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        let KindVar(var) = self;
        write!(f, "k{}", var)
    }
}

impl std::fmt::Display for Kind {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        match self {
            Kind::Star => {
                write!(f, "*")
            }
            Kind::Var(var) => {
                write!(f, "{}", var)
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

impl std::fmt::Display for TypeVar {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        let TypeVar(var) = self;
        write!(f, "t{}", var)
    }
}

impl std::fmt::Display for Type {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        match &self.base {
            BaseType::Var(var) => {
                write!(f, "{}", var)?;
                for arg in self.args.iter() {
                    if let BaseType::Func = &arg.base {
                        write!(f, " ({})", arg)?;
                    } else if let BaseType::Var(_) = &arg.base && arg.args.len() > 0 {
                        write!(f, " ({})", arg)?;
                    } else if let BaseType::Decl(_) = &arg.base && arg.args.len() > 0 {
                        write!(f, " ({})", arg)?;
                    } else {
                        write!(f, " {}", arg)?;
                    }
                }
                Ok(())
            }
            BaseType::Decl(name) => {
                write!(f, "{}", name)?;
                for arg in self.args.iter() {
                    if let BaseType::Func = &arg.base {
                        write!(f, " ({})", arg)?;
                    } else if let BaseType::Var(_) = &arg.base && arg.args.len() > 0 {
                        write!(f, " ({})", arg)?;
                    } else if let BaseType::Decl(_) = &arg.base && arg.args.len() > 0 {
                        write!(f, " ({})", arg)?;
                    } else {
                        write!(f, " {}", arg)?;
                    }
                }
                Ok(())
            }
            BaseType::Func => {
                if self.args.len() == 2 {
                    if let BaseType::Func = &self.args[0].base {
                        write!(f, "({}) -> {}", self.args[0], self.args[1])
                    } else {
                        write!(f, "{} -> {}", self.args[0], self.args[1])
                    }
                } else {
                    write!(f, "(->)")?;
                    for arg in self.args.iter() {
                        if let BaseType::Func = &arg.base {
                            write!(f, " ({})", arg)?;
                        } else if let BaseType::Var(_) = &arg.base && arg.args.len() > 0 {
                            write!(f, " ({})", arg)?;
                        } else if let BaseType::Decl(_) = &arg.base && arg.args.len() > 0 {
                            write!(f, " ({})", arg)?;
                        } else {
                            write!(f, " {}", arg)?;
                        }
                    }
                    Ok(())
                }
            }
            BaseType::Tuple(_) => {
                write!(f, "({}", self.args[0])?;
                for arg in self.args.iter().skip(1) {
                    write!(f, ", {}", arg)?;
                }
                write!(f, ")")
            }
            BaseType::List => {
                if let Some(arg) = self.args.get(0) {
                    write!(f, "[{}]", arg)
                } else {
                    write!(f, "[]")
                }
            }
            BaseType::I32 => write!(f, "i32"),
            BaseType::I64 => write!(f, "i64"),
            BaseType::F32 => write!(f, "f32"),
            BaseType::F64 => write!(f, "f64"),
            BaseType::Char => write!(f, "char"),
            BaseType::Bool => write!(f, "bool"),
            BaseType::Unit => write!(f, "()"),
            BaseType::World => write!(f, "#world"),
            BaseType::File => write!(f, "file"),
        }
    }
}

impl std::fmt::Display for ClassQuant {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        let ClassQuant(cls, var) = self;
        write!(f, "{} {}", cls, var)
    }
}


impl std::fmt::Display for PolyType {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> Result<(), std::fmt::Error> {
        if self.quants.len() == 0 {
            write!(f, "{}", self.typ)
        } else {
            let quant = &self.quants[0];
            write!(f, "{{{}", quant)?;
            for quant in self.quants.iter().skip(1) {
                write!(f, ", {}", quant)?;
            }
            write!(f, "}} => {}", self.typ)
        }
    }
}

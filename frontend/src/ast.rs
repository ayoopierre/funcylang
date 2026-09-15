#![allow(unused)]

#[derive(Clone, Debug)]
pub struct Program {
    pub funcdecls: Vec<FuncDecl>,
    pub datadecls: Vec<DataDecl>,
    pub nwtpdecls: Vec<NwtpDecl>,
    pub typedecls: Vec<TypeDecl>,
}

#[derive(Clone, Debug)]
pub struct FuncDecl(pub String, pub Vec<String>, pub Expr); // Pat

#[derive(Clone, Debug)]
pub enum Expr {
    Var(String),
    Int(i32),
    Float(f64),
    //Char(char),
    App(Box<Expr>, Box<Expr>),
    Let(Vec<(String, Expr)>, Box<Expr>), // Pat
    If(Box<Expr>, Box<Expr>, Box<Expr>),
    Lam(Vec<String>, Box<Expr>), // Pat
    Unit,
    True,
    False,
    World,
    Error,
}

#[derive(Clone, Debug)]
pub struct DataDecl(pub String, pub Vec<String>, pub Vec<Ctr>);

#[derive(Clone, Debug)]
pub struct Ctr(pub String, pub Vec<Type>);

#[derive(Clone, Debug)]
pub struct NwtpDecl(pub String, pub Vec<String>, pub String, pub Type);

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

impl Program {
    pub fn new() -> Self {
        Self {
            funcdecls: Vec::new(),
            datadecls: Vec::new(),
            nwtpdecls: Vec::new(),
            typedecls: Vec::new(),
        }
    }
}

use std::range::Range;
use std::path::PathBuf;

use lalrpop_util::ParseError;
use crate::parser::Token;
use colored::Colorize;

#[derive(Debug)]
pub struct File {
    pub name: PathBuf,
    pub content: String,
    pub lines: Vec<Range<usize>>,
}

#[derive(Clone, Copy, Debug)]
pub struct Loc {
    pub file: &'static File,
    pub range: Range<usize>,
}

impl std::ops::Add for Loc {
    type Output = Loc;

    fn add(self, other: Loc) -> Loc {
        use std::cmp::{min, max};
        Loc {
            file: self.file,
            range: Range {
                start: min(self.range.start, other.range.start),
                end: max(self.range.end, other.range.end),
            },
        }
    }
}

impl std::ops::AddAssign for Loc {
    fn add_assign(&mut self, other: Loc) {
        *self = *self + other;
    }
}

pub fn loc(file: &'static File, start: usize, end: usize) -> Loc {
    Loc {
        file,
        range: Range { start, end },
    }
}

impl std::fmt::Display for Loc {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        if let Some((i, line)) = self.file.lines.iter().enumerate().find(|(_, line)| line.contains(&self.range.start)) {
            let start = self.range.start - line.start;
            if let Some((j, _)) = self.file.lines.iter().enumerate().find(|(_, line)| line.contains(&(self.range.end - 1))) {
                if i == j {
                    let end = self.range.end - line.start;
                    writeln!(f, "in file {} line {}", self.file.name.to_string_lossy().bold(), i + 1)?;
                    writeln!(f, "{}", &self.file.content[*line])?;
                    if f.alternate() {
                        writeln!(f, "{}", format!("{}{}", " ".repeat(start), "^".repeat(end - start)).blue())
                    } else {
                        writeln!(f, "{}", format!("{}{}", " ".repeat(start), "^".repeat(end - start)).red())
                    }
                } else {
                    writeln!(f, "in file {} lines {} to {}", self.file.name.to_string_lossy().bold(), i + 1, j + 1)
                }
            } else {
                writeln!(f, "in file {} line {}", self.file.name.to_string_lossy().bold(), i + 1)?;
                writeln!(f, "{}", &self.file.content[*line])?;
                if f.alternate() {
                    writeln!(f, "{}", format!("{}^", " ".repeat(start)).blue())
                } else {
                    writeln!(f, "{}", format!("{}^", " ".repeat(start)).red())
                }
            }
        } else {
            writeln!(f, "in file {}", self.file.name.to_string_lossy().bold())
        }
    }
}

#[derive(Debug)]
pub enum CompileError {
    IO(Option<Loc>, Option<PathBuf>, std::io::Error),
    Filename(PathBuf),

    InvalidToken(Loc),
    UnrecognizedEof(Loc, Vec<String>),
    UnrecognizedToken(Loc, Vec<String>),
    ExtraToken(Loc),

    Literal(Loc, &'static str),
    Precedence(Loc, String),

    TypeExists(Loc, String),

    VarExists(Loc, String),
    VarNotFound(Loc, String),

    Kind(String),

    AliasArity(Loc, String),

    ClassExists(Loc, String),
    ClassNotFound(Loc, String),

    InstanceNotFound(String),
    InstanceAmbiguous(String),

    MethodExists(String),
    MethodExtra(String),
    MethodNotFound(String),

    QuantMissing(String, String),
    QuantExtra(String),

    TypeDeclared(Loc, String),

    FuncExists(Loc, String),
    FuncNotFound(Loc, String),

    CtrNotFound(Loc, String),
    PatArity(Loc, usize),
    PatRefut(Loc),
    PatNotCtr(Loc),

    LocalNotFound(Loc, String),

    TypeNotKnown(String),
    Type(String),

    NoMain,

    Context(Loc, &'static str, Box<CompileError>),

    Json,
}

impl std::fmt::Display for CompileError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            CompileError::IO(loc, filename, e) => {
                if let Some(filename) = filename {
                    writeln!(f, "{}", format!("{}: {}", filename.display(), e).red())?;
                } else {
                    writeln!(f, "{}", e.to_string().red())?;
                }
                if let Some(loc) = loc {
                    write!(f, "{}", loc)?;
                }
                Ok(())
            }
            CompileError::Filename(filename) => {
                writeln!(f, "{}", format!("{}: not a valid funcylang file name", filename.display()).red())
            }
            CompileError::InvalidToken(loc) => {
                writeln!(f, "{}", "parse error: invalid token".red())?;
                write!(f, "{}", loc)
            }
            CompileError::UnrecognizedEof(loc, expected) => {
                writeln!(f, "{}", "parse error: unexpected EOF".red())?;
                write!(f, "expected one of:")?;
                for tok in expected.into_iter() {
                    write!(f, " {}", tok)?;
                }
                writeln!(f)?;
                write!(f, "{}", loc)
            }
            CompileError::UnrecognizedToken(loc, expected) => {
                writeln!(f, "{}", "parse error: unexpected token".red())?;
                write!(f, "expected one of:")?;
                for tok in expected.into_iter() {
                    write!(f, " {}", tok)?;
                }
                writeln!(f)?;
                write!(f, "{}", loc)
            }
            CompileError::ExtraToken(loc) => {
                writeln!(f, "{}", "parse error: unexpected token".red())?;
                write!(f, "{}", loc)
            }
            CompileError::Literal(loc, lit) => {
                writeln!(f, "{}", format!("parse error: not a valid {} literal", lit).red())?;
                write!(f, "{}", loc)
            }
            CompileError::Precedence(loc, op) => {
                writeln!(f, "{}", format!("parse error: operator ({}) without declared precedence", op).red())?;
                write!(f, "{}", loc)
            }
            CompileError::TypeExists(loc, name) => {
                writeln!(f, "{}", format!("parse error: type name '{}' already used", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::VarExists(loc, name) => {
                writeln!(f, "{}", format!("parse error: type variable '{}' already used", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::VarNotFound(loc, name) => {
                writeln!(f, "{}", format!("parse error: type variable '{}' not found", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::Kind(msg) => {
                writeln!(f, "{}", format!("kind error: {}", msg).red())
            }
            CompileError::AliasArity(loc, name) => {
                writeln!(f, "{}", format!("type error: type alias '{}' not fully applied", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::ClassExists(loc, name) => {
                writeln!(f, "{}", format!("parse error: type class name '{}' already used", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::ClassNotFound(loc, name) => {
                writeln!(f, "{}", format!("parse error: type class '{}' not found", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::InstanceNotFound(name) => {
                writeln!(f, "{}", format!("type error: no instance for {}", name).red())
            }
            CompileError::InstanceAmbiguous(name) => {
                writeln!(f, "{}", format!("type error: multiple instances for {}", name).red())
            }
            CompileError::MethodExists(name) => {
                writeln!(f, "{}", format!("instance error: duplicated implementation for '{}'", name).red())
            }
            CompileError::MethodExtra(name) => {
                writeln!(f, "{}", format!("instance error: function '{}' not found in class definition", name).red())
            }
            CompileError::MethodNotFound(name) => {
                writeln!(f, "{}", format!("instance error: implementation for '{}' missing", name).red())
            }
            CompileError::QuantMissing(quant, decl) => {
                writeln!(f, "{}", format!("type error: missing class constraint ({}) in declared type ({})", quant, decl).red())
            }
            CompileError::QuantExtra(quant) => {
                writeln!(f, "{}", format!("type error: class constraint ({}) not declared in instance", quant).red())
            }
            CompileError::TypeDeclared(loc, name) => {
                writeln!(f, "{}", format!("parse error: type for function '{}' already declared", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::FuncExists(loc, name) => {
                writeln!(f, "{}", format!("parse error: function name '{}' already used", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::FuncNotFound(loc, name) => {
                writeln!(f, "{}", format!("parse error: function '{}' not found", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::CtrNotFound(loc, name) => {
                writeln!(f, "{}", format!("parse error: constructor with name '{}' not found", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::PatArity(loc, arity) => {
                writeln!(f, "{}", format!("parse error: {} fields were expected in pattern", arity).red())?;
                write!(f, "{}", loc)
            }
            CompileError::PatRefut(loc) => {
                writeln!(f, "{}", "parse error: refutable pattern".red())?;
                write!(f, "{}", loc)
            }
            CompileError::PatNotCtr(loc) => {
                writeln!(f, "{}", "parse error: not a constructor pattern".red())?;
                write!(f, "{}", loc)
            }
            CompileError::LocalNotFound(loc, name) => {
                writeln!(f, "{}", format!("parse error: local with name '{}' not found", name).red())?;
                write!(f, "{}", loc)
            }
            CompileError::TypeNotKnown(name) => {
                writeln!(f, "{}", format!("type error: the type of function '{}' is not yet known", name).red())
            }
            CompileError::Type(msg) => {
                writeln!(f, "{}", format!("type error: {}", msg).red())
            }
            CompileError::NoMain => {
                writeln!(f, "{}", "error: function 'main' not found".red())
            }
            CompileError::Context(loc, decl, e) => {
                write!(f, "{}", e)?;
                writeln!(f, "{}", format!("in {}:", decl).red())?;
                write!(f, "{:#}", loc)
            }
            CompileError::Json => {
                write!(f, "{}", "error: emitting json failed".red())
            }
        }
    }
}

impl CompileError {
    pub fn from_parse(e: ParseError<usize, Token<'_>, CompileError>, file: &'static File) -> Self {
        match e {
            ParseError::InvalidToken { location } => {
                let loc = Loc { file, range: Range { start: location, end: location + 1 } };
                CompileError::InvalidToken(loc)
            }
            ParseError::UnrecognizedEof { location, expected } => {
                let loc = Loc { file, range: Range { start: location, end: location + 1 } };
                CompileError::UnrecognizedEof(loc, expected)
            }
            ParseError::UnrecognizedToken { token: (start, _, end), expected } => {
                let loc = Loc { file, range: Range { start, end } };
                CompileError::UnrecognizedToken(loc, expected)
            }
            ParseError::ExtraToken { token: (start, _, end) } => {
                let loc = Loc { file, range: Range { start, end } };
                CompileError::ExtraToken(loc)
            }
            ParseError::User { error } => error,
        }
    }
}

impl std::error::Error for CompileError {}

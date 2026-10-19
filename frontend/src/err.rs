use std::range::Range;

use lalrpop_util::ParseError;
use crate::parser::Token;
use colored::Colorize;

#[derive(Debug)]
pub struct File {
    pub name: String,
    pub content: String,
    pub lines: Vec<Range<usize>>,
}

#[derive(Clone, Copy, Debug)]
pub struct Location {
    pub file: &'static File,
    pub range: Range<usize>,
}

impl std::fmt::Display for Location {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        if let Some((i, line)) = self.file.lines.iter().enumerate().find(|(_, line)| line.contains(&self.range.start)) {
            let start = self.range.start - line.start;
            if let Some((j, _)) = self.file.lines.iter().enumerate().find(|(_, line)| line.contains(&(self.range.end - 1))) {
                if i == j {
                    let end = self.range.end - line.start;
                    writeln!(f, "in file {} line {}", self.file.name.bold(), i + 1)?;
                    writeln!(f, "{}", &self.file.content[*line])?;
                    writeln!(f, "{}", format!("{}^{}", " ".repeat(start), "~".repeat(end - start - 1)).red())
                } else {
                    writeln!(f, "in file {} lines {} to {}", self.file.name.bold(), i + 1, j + 1)
                }
            } else {
                writeln!(f, "in file {} line {}", self.file.name.bold(), i + 1)?;
                writeln!(f, "{}", &self.file.content[*line])?;
                writeln!(f, "{}", format!("{}^", " ".repeat(start)).red())
            }
        } else {
            writeln!(f, "in file {}", self.file.name.bold())
        }
    }
}

#[derive(Debug)]
pub enum CompileError {
    File(String, std::io::Error),
    InvalidToken(Location),
    UnrecognizedEof(Location, Vec<String>),
    UnrecognizedToken(Location, Vec<String>),
    ExtraToken(Location),
}

impl CompileError {
    pub fn from_parse(e: ParseError<usize, Token<'_>, CompileError>, file: &'static File) -> Self {
        match e {
            ParseError::InvalidToken { location } => {
                let loc = Location { file, range: Range { start: location, end: location + 1 } };
                CompileError::InvalidToken(loc)
            }
            ParseError::UnrecognizedEof { location, expected } => {
                let loc = Location { file, range: Range { start: location, end: location + 1 } };
                CompileError::UnrecognizedEof(loc, expected)
            }
            ParseError::UnrecognizedToken { token: (start, _, end), expected } => {
                let loc = Location { file, range: Range { start, end } };
                CompileError::UnrecognizedToken(loc, expected)
            }
            ParseError::ExtraToken { token: (start, _, end) } => {
                let loc = Location { file, range: Range { start, end } };
                CompileError::ExtraToken(loc)
            }
            ParseError::User { error } => error,
        }
    }
}

impl std::fmt::Display for CompileError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            CompileError::File(name, e) => {
                writeln!(f, "{}", format!("{}: {}", name, e).red())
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
        }
    }
}

impl std::error::Error for CompileError {}

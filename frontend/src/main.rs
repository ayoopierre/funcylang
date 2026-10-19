use std::fs::File;
use std::io::Read;
use std::process::ExitCode;
use std::collections::HashSet;

use clap::Parser;
use lalrpop_util::lalrpop_mod;

use err::CompileError;

lalrpop_mod!(parser);
mod ast;
mod tir;
mod err;

#[derive(Parser, Debug)]
struct Options {
    name: String,
}

pub fn parse_file(name: String, parsed: &mut HashSet<String>, prog: &mut ast::Program) -> Result<(), CompileError> {
    if parsed.contains(&name) {
        return Ok(());
    }
    parsed.insert(name.clone());
    let filename = format!("{}.fl", name);
    let mut file = File::open(&filename).map_err(|e| CompileError::File(filename.clone(), e))?;
    let mut content = String::new();
    file.read_to_string(&mut content).map_err(|e| CompileError::File(filename.clone(), e))?;

    let lines: Vec<_> = content.lines().map(|l| content.substr_range(l).unwrap()).collect();
    let file = Box::leak(Box::new(err::File {
        name: filename,
        content,
        lines,
    }));

    parser::ProgramParser::new().parse(file, parsed, prog, &file.content).map_err(|e| CompileError::from_parse(e, file))
}

fn run() -> Result<(), CompileError> {
    let opts = Options::parse();

    let mut parsed = HashSet::new();
    let mut prog = ast::Program::new();
    parse_file(opts.name, &mut parsed, &mut prog)?;

    prog.deinfix();

    tir::typecheck(prog);

    Ok(())
}

fn main() -> ExitCode {
    match run() {
        Ok(()) => ExitCode::SUCCESS,
        Err(e) => {
            eprint!("{}", e);
            ExitCode::FAILURE
        }
    }
}

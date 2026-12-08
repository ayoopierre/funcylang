use std::env;
use std::fs::File;
use std::path::{Path, PathBuf};
use std::ffi::OsString;
use std::io::Read;
use std::process::ExitCode;
use std::collections::HashSet;

use clap::Parser;
use lalrpop_util::lalrpop_mod;

use err::CompileError;

lalrpop_mod!(parser);
mod ast;
mod err;
mod tir;
mod hir;

/// The funcylang compiler
#[derive(Parser, Debug)]
struct Options {
    /// Input file
    path: PathBuf,

    /// Output file
    #[arg(short, value_name="PATH")]
    output: Option<PathBuf>,

    /// Print kinds of all types
    #[arg(long)]
    pkinds: bool,

    /// Print types of all functions
    #[arg(long)]
    ptypes: bool,

    /// Print IR passed to backend
    #[arg(long)]
    pfuncs: bool,

    /// Pretty-print output JSON
    #[arg(long)]
    pretty: bool,

    // /// Compile with the (limited) rust backend
    // #[cfg(feature = "backend")]
    // #[arg(long)]
    // rustbackend: bool
}

pub fn parse_file(name: OsString, parsed: &mut HashSet<OsString>, prog: &mut ast::Program) -> Result<(), CompileError> {
    if parsed.contains(&name) {
        return Ok(());
    }
    parsed.insert(name.clone());

    let mut filename = Path::new(&name).to_path_buf();
    filename.add_extension("fl");

    let mut file = File::open(&filename).map_err(|e| CompileError::IO(None, Some(filename.clone()), e))?;
    let mut content = String::new();
    file.read_to_string(&mut content).map_err(|e| CompileError::IO(None, Some(filename.clone()), e))?;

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

    let ext = opts.path.extension()
        .ok_or(CompileError::Filename(opts.path.clone()))?;

    if ext != "fl" {
        return Err(CompileError::Filename(opts.path.clone()));
    }

    let name = opts.path.file_stem()
        .ok_or(CompileError::Filename(opts.path.clone()))?
        .to_os_string();

    let full_path = opts.path.canonicalize()
        .map_err(|e| CompileError::IO(None, Some(opts.path.clone()), e))?;
    let working_dir = full_path.parent()
        .ok_or(CompileError::Filename(opts.path.clone()))?;

    env::set_current_dir(working_dir)
        .map_err(|e| CompileError::IO(None, Some(working_dir.into()), e))?;

    let _outfile = if let Some(output) = opts.output.clone() {
        output
    } else {
        PathBuf::from(name.clone())
    };

    let mut parsed = HashSet::new();
    let mut prog = ast::Program::new();
    parse_file(name, &mut parsed, &mut prog)?;

    prog.deinfix()?;

    let prog = tir::typecheck(&prog, opts.pkinds, opts.ptypes)?;

    if opts.pfuncs {
        eprint!("{}", prog);
    }

    let stream = std::io::stdout();
    if opts.pretty {
        prog.emit_json_pretty(stream)?;
    } else {
        prog.emit_json(stream)?;
    }

    // #[cfg(feature = "backend")]
    // if opts.rustbackend {
    // }

    //eprintln!("output: {}", outfile.display());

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

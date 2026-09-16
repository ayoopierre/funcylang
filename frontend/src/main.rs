use std::io::Read;

use lalrpop_util::lalrpop_mod;

lalrpop_mod!(parser);
mod ast;
mod tir;

fn main() {
    let mut input = String::new();
    let mut file = std::io::stdin();
    file.read_to_string(&mut input).unwrap();

    let mut prog = ast::Program::new();
    parser::ProgramParser::new().parse(&mut prog, &input).unwrap();
    prog.deinfix();
    tir::typecheck(prog);
}

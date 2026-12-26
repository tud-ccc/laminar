use clap::Parser as ArgParser;
use std::{path::PathBuf, process};

use ulf_parser::{
    ast::dump::{dump, DumpFormat, Walk},
    ULFParser,
};

#[derive(ArgParser)]
#[clap(version, long_about = None)]
struct Args {
    #[clap(required = true, value_parser)]
    filename: PathBuf,
    /// Print the AST in this format instead of the MLIR.
    #[clap(long, value_enum)]
    dump: Option<DumpFormat>,
    /// How --dump walks the AST.
    #[clap(long, value_enum, default_value = "recursive", requires = "dump")]
    walk: Walk,
    /// Let --dump print the AST after elaboration, with banks expanded.
    #[clap(long, requires = "dump")]
    elaborated: bool,
}

fn main() {
    if let Err(e) = run() {
        eprintln!("{e:?}");
        process::exit(1);
    }
}

fn run() -> miette::Result<()> {
    let args = Args::parse();
    let input_path = args.filename;

    eprintln!("[1/2] Parsing ...");

    let mut parser = ULFParser::new(input_path.clone());
    let src = parser.load_source(&input_path)?.to_string();
    let ast = ULFParser::parse_source(&src, &input_path.display().to_string())?;
    if let Some(format) = args.dump {
        let model = if args.elaborated {
            ULFParser::elaborate(&ast, &input_path.display().to_string(), &src)?
        } else {
            ast
        };
        print!("{}", dump(&model, format, args.walk));
        return Ok(());
    }
    let expanded = ULFParser::elaborate(&ast, &input_path.display().to_string(), &src)?;
    let mlir = ULFParser::ast_to_mlir(&expanded)?;

    println!("{mlir}");
    eprintln!("[2/2] Success ✓ ...");
    Ok(())
}

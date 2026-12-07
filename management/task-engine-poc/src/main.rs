use cirnet_task_engine_poc::{assess, Input};
use std::{env, process::ExitCode};

fn main() -> ExitCode {
    let mut args = env::args().skip(1);
    let prerequisite = match (args.next().as_deref(), args.next()) {
        (Some("before"), None) => {
            Input::operational(include_str!("../fixtures/prerequisite-in-review.md"))
        }
        (Some("after"), None) => {
            Input::historical(include_str!("../fixtures/prerequisite-accepted.md"))
        }
        _ => {
            eprintln!("Usage: cirnet-task-engine-poc before|after");
            return ExitCode::from(2);
        }
    };
    let dependent = Input::operational(include_str!("../fixtures/dependent.md"));
    match assess(&[prerequisite, dependent]) {
        Ok(assessment) => {
            println!("{}", assessment.to_json());
            ExitCode::SUCCESS
        }
        Err(error) => {
            eprintln!("Invalid synthetic task corpus: {error:?}");
            ExitCode::from(2)
        }
    }
}

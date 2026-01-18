
  lf.reactor @Sender {
    lf.output @out : i32
    lf.state @count : i32 = 0 : i32
    lf.timer @t offset = 0 period = 1000000000
    lf.reaction triggers = [@t] effects = [@out] { }
  }

  lf.reactor @Receiver {
    lf.input @in : i32
    lf.reaction triggers = [@in] { }
  }


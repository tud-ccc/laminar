lf.reactor @Sender {
        lf.output @out : i32
        lf.state @count : i32 = 0 : i32
        lf.timer @t offset = 0 period = 5000000000
        lf.reaction triggers = [@t] effects = [@out] {
            lf.return
        }
    }

    lf.reactor @Receiver {
        lf.input @in : i32
        lf.reaction triggers = [@in] {
            lf.return
        }
    }

    lf.reactor @Main {
        lf.instance @s of @Sender
        lf.instance @r of @Receiver
    }

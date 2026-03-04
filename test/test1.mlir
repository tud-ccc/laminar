lf.reactor @Sender() {
    lf.timer @t(0, 1 sec) // enums
    lf.action @notify logical
    lf.action @data logical : i32

    lf.reaction @s() -> i32 {
        %c = arith.constant 42 : i32
        lf.return %c : i32
    } {timer = @t}
}

func.func @Sender-s() -> i32 {
    %c = arith.constant 42 : i32
    func.return %c : i32
}

lf.reactor @Main() {
    %test0 = lf.instance @s() of @Sender : () -> i32
    lf.isntance @r(%test0) of Receiver : (i32) -> ()
}

func.func private @logical_action(...) -> i32

func.func @Main() {
    %test0 = func.call @Sender-s() : () -> i32
    func.call @Receiver-r(%test0) : (i32) -> ()
    func.return
}


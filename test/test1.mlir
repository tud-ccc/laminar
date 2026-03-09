rflow.reactor @Sender() {
    rflow.timer @t(0, 1 sec) // enums
    rflow.action @notify logical
    rflow.action @data logical : i32

    rflow.reaction @s() -> i32 {
        %c = arith.constant 42 : i32
        rflow.return %c : i32
    } {timer = @t}
}

func.func @Sender-s() -> i32 {
    %c = arith.constant 42 : i32
    func.return %c : i32
}

rflow.reactor @Main() {
    %test0 = rflow.instance @s() of @Sender : () -> i32
    rflow.isntance @r(%test0) of Receiver : (i32) -> ()
}

func.func private @logical_action(...) -> i32

func.func @Main() {
    %test0 = func.call @Sender-s() : () -> i32
    func.call @Receiver-r(%test0) : (i32) -> ()
    func.return
}


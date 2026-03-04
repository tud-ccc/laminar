lf.reactor @Sender() -> i32 {
    lf.timer @t(0, 1 sec)
    
    lf.reaction @send() -> i32 {
        %c = arith.constant 42 : i32
        lf.return %c : i32
    } {triggers = [@t]}
}

lf.reactor @Receiver(%in: i32) {
    lf.reaction @handle(%val: i32) {
        lf.print %val : i32
        lf.return
    } {triggers = [@in]}
}

lf.reactor @Main() {
    %out = lf.instance @Sender as @s() : () -> i32
    lf.instance @Receiver as @r(%out) : (i32) -> ()
}
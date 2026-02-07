lf.reactor @Sender() -> (%out: i32) {
    lf.timer @t offset = 0 period = 1000000000
    
    lf.reaction triggers = [@t] effects = [@out] {
        %c = arith.constant 42 : i32
        lf.set %out = %c : i32
        lf.return
    }
}

lf.reactor @Receiver(%in: i32) -> () {
    lf.reaction triggers = [@in] {
        lf.print %in : i32
        lf.return
    }
}

lf.reactor @Main() -> () {
    lf.instance @s of @Sender
    lf.instance @r of @Receiver
    lf.connection @s::@out -> @r::@in
}
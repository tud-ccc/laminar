// Test new syntax

lf.reactor @Sender() -> (%out: i32) {
    lf.timer @t(0, 1 sec)
    lf.action @notify logical
    lf.action @data logical : i32
    
    lf.reaction(@t) -> @out {
        %c = arith.constant 42 : i32
        lf.set %out, %c : i32
        lf.return
    }
}

lf.reactor @Receiver(%in: i32) -> () {
    lf.action @physical_event physical : i32
    
    lf.reaction(@in) {
        lf.print %in : i32
        lf.return
    }
}

lf.reactor @Counter() -> (%count: i32) {
    lf.state @counter : i32 = 12
    lf.state @name : i32
    lf.timer @heartbeat(0, 100 msec)
    
    lf.reaction(@heartbeat) -> @count {
        %c = lf.load @counter : i32
        %one = arith.constant 1 : i32
        %new = arith.addi %c, %one : i32
        lf.store @counter = %new : i32
        lf.set %count, %new : i32
        lf.return
    }
}

lf.reactor @Main() -> () {
    lf.instance @s of @Sender
    lf.instance @r of @Receiver
    lf.connection @s::@out -> @r::@in
}
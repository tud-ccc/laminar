
lf.reactor @Sender {
    lf.output @out : i32
    lf.state @count : i32 = 0 : i32
    lf.timer @t offset = 0 period = 1000000000
    
    lf.reaction triggers = [@t] effects = [@out] {
        %count = lf.get @count : i32
        %one = arith.constant 1 : i32
        %new_count = arith.addi %count, %one : i32
        lf.set @count = %new_count : i32
        lf.set @out = %new_count : i32
        lf.return
    }
}

lf.reactor @Receiver {
    lf.input @in : i32
    
    lf.reaction triggers = [@in] {
        %val = lf.get @in : i32
        lf.print %val : i32
        lf.return
    }
}

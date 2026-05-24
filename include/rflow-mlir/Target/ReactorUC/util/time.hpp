//
// Created by tanneberger on 5/24/26.
//

#ifndef RFLOW_MLIR_TIME_HPP
#define RFLOW_MLIR_TIME_HPP

#include <rflow-mlir/Dialect/RFlow/IR/RFlowAttributes.h.inc>
#include <string>
#include <format>

class CodeGenTimeUnit {
private:
    mlir::rflow::TimeUnit time_unit_;
public:
    CodeGenTimeUnit(mlir::rflow::TimeUnit time_unit) : time_unit_(time_unit) {}

    auto emit_code() -> std::string {
        switch (time_unit_) {
            case mlir::rflow::TimeUnit::Nanosecond: return "NSEC";
            case mlir::rflow::TimeUnit::Microsecond: return "USEC";
            case mlir::rflow::TimeUnit::Millisecond: return "MSEC";
            case mlir::rflow::TimeUnit::Second: return "SEC";
            case mlir::rflow::TimeUnit::Minute: return "MIN";
            case mlir::rflow::TimeUnit::Hour: return "HOUR";
            case mlir::rflow::TimeUnit::Day: return "DAY";
            case mlir::rflow::TimeUnit::Week: return "WEEK";
            default: return "UNKNOWN";
        }
    }

};


class CodeGenTimeValue {
private:
    std::string unit_string_{};
    size_t unit_value_ = 0;
public:
    CodeGenTimeValue(mlir::rflow::TimeAttr time_attr) {
        unit_string_ = CodeGenTimeUnit(time_attr.getUnit()).emit_code();
        unit_value_ = time_attr.getValue();
    };
    explicit CodeGenTimeValue(const std::string& unit_string, std::size_t unit_value) {
        unit_string_ = unit_string;
        unit_value_ = unit_value;
    }

    auto emit_code() const -> std::string {
        return std::format("{}({})", unit_string_, unit_value_);
    }
};


#endif // RFLOW_MLIR_TIME_HPP
